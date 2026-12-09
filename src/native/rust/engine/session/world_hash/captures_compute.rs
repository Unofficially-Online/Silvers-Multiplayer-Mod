//! A capture's open, the full capture and the spread census (C: world_capture_shield_time, world_capture_open,
//! world_hash_capture_with, world_hash_capture, world_spread_step). The rows themselves are hashed into the
//! roots by the kept C part (roots.h: world_capture_run, world_capture_close, world_capture_discard).
use x4::data::universe_id;
use x4::{image, os};

use super::c_api::{
    FindFn, capture_close, capture_discard, capture_run, created_capture_rows, created_ready,
    find_live_select, hash_init, items_ready, nav_build_open, nav_layout_pins, record_join, shield_canonical,
    shield_time_set, static_reset, static_tick_at, static_tick_count, x4_find,
};
use super::objects_find::view_anchor_read;
use super::state::{STATE, stage};

/// With canonical shields, the shield clock of this tick from X4's thread block; false when it does not read
/// or is not finite.
pub fn shield_time() -> bool {
    if !shield_canonical() {
        return true;
    }
    stage(c"shield_time");
    let block = x4::tls::x4_block();
    if block.is_null() {
        return false;
    }
    match x4::c::Reader::GATE.read::<f64>(block.offset(x4::data::thread_block::proposed::GAME_TIME)) {
        Some(now) => {
            shield_time_set(now);
            now.is_finite()
        }
        None => false,
    }
}

/// Open a capture at `tick`: checks, the table on first use, the created rows taken up, the counters zeroed.
pub fn open(tick: u64, schema: u32, find: FindFn, spread: bool) -> bool {
    record_join();
    capture_discard();
    STATE.hooks.find_raw.set(find);
    find_live_select();
    stage(c"schema");
    if (schema != 1 && schema != 2) || (STATE.census.scans.get() != 0 && schema != STATE.census.schema.get())
    {
        return false;
    }
    static_reset(tick);
    let listed = static_tick_count();
    for i in 0..listed {
        if static_tick_at(i) == tick {
            super::c_api::static_now_set();
        }
    }
    // The per-item observers and WORLD_STATIC rows describe one tick: no spread with them.
    if spread
        && (listed != 0 || STATE.hooks.member_note.get().is_some() || STATE.hooks.after_item.get().is_some())
    {
        stage(c"spread_observers");
        return false;
    }
    STATE.census.schema.set(schema);
    if !shield_time() {
        return false;
    }
    stage(c"nav_layout_pins");
    if schema == 2 && !nav_layout_pins() {
        return false;
    }
    stage(c"initialization");
    if !items_ready() && !hash_init() {
        return false;
    }
    let map = image::load_global(&universe_id::global::MAP);
    if map.is_null()
        || STATE.census.failures.get() != 0
        || (STATE.census.scans.get() != 0 && tick <= STATE.census.tick.get())
    {
        return false;
    }
    view_anchor_read();
    if created_ready() {
        stage(c"created_rows");
        if !created_capture_rows(map) {
            return false;
        }
    }
    let total = STATE.census.count.get().wrapping_add(STATE.census.created_count.get());
    STATE.capture.total.set(total);
    STATE.capture.next.set(0);
    STATE.capture.watch.set(0);
    STATE.capture.last_tick.set(tick);
    let census = &STATE.census;
    census.changes.set(0);
    census.alive.set(0);
    census.class_unknown.set(0);
    census.motion_unknown.set(0);
    census.parent_unknown.set(0);
    if schema == 2 {
        nav_build_open(total);
    }
    STATE.capture.is_open.set(1);
    true
}

/// A whole capture at one tick through `find`; an open spread cycle is dropped (C: world_hash_capture_with).
pub fn capture_with(tick: u64, schema: u32, find: FindFn) -> bool {
    if STATE.capture.is_open.get() != 0 {
        STATE.spread.cancels.set(STATE.spread.cancels.get() + 1);
    }
    let ok = open(tick, schema, find, false)
        && capture_run(tick, STATE.capture.total.get())
        && capture_close(tick);
    if !ok {
        capture_discard();
    }
    ok
}

/// A whole capture through X4's own find (C: world_hash_capture).
pub fn capture(tick: u64, schema: u32) -> bool {
    capture_with(tick, schema, x4_find())
}

/// Microseconds between two performance counter readings (0 without a frequency).
fn elapsed_us(start: i64, stop: i64, frequency: i64) -> u64 {
    if frequency != 0 { (stop.wrapping_sub(start).wrapping_mul(1_000_000) / frequency) as u64 } else { 0 }
}

/// One part of a spread cycle [first, publish]: the cycle opens at `first`, each tick reads its share of the
/// rows, the last part (or `finish`) publishes; `published` says whether it did (C: world_spread_step).
#[allow(clippy::too_many_arguments)]
pub fn spread_step(
    tick: u64,
    first: u64,
    publish: u64,
    finish: bool,
    schema: u32,
    find: FindFn,
    published: &mut bool,
) -> bool {
    *published = false;
    let start = os::performance_counter();
    stage(c"spread_cycle");
    if first < 2 || publish < first || tick < first || tick > publish {
        return false;
    }
    let spread = &STATE.spread;
    if tick == first {
        if STATE.capture.is_open.get() != 0 {
            spread.cancels.set(spread.cancels.get() + 1);
        }
        if !open(tick, schema, find, true) {
            capture_discard();
            return false;
        }
        spread.first.set(first);
        spread.publish.set(publish);
        spread.sum_us.set(0);
    } else if STATE.capture.is_open.get() == 0
        || spread.first.get() != first
        || spread.publish.get() != publish
        || schema != STATE.census.schema.get()
    {
        return false;
    }
    let total = u64::from(STATE.capture.total.get());
    let span = publish - first + 1;
    let end = if finish || tick == publish {
        total as u32
    } else {
        (total.wrapping_mul(tick - first + 1) / span) as u32
    };
    if !capture_run(tick, end) {
        capture_discard();
        return false;
    }
    if u64::from(end) == total {
        if !capture_close(tick) {
            return false;
        }
        *published = true;
        spread.cycles.set(spread.cycles.get() + 1);
        if tick != publish {
            spread.early.set(spread.early.get() + 1);
        }
    }
    let stop = os::performance_counter();
    let us = elapsed_us(start, stop, os::performance_frequency());
    spread.parts.set(spread.parts.get() + 1);
    spread.part_us.set(us);
    if us > spread.part_max_us.get() {
        spread.part_max_us.set(us);
    }
    spread.sum_us.set(spread.sum_us.get().wrapping_add(us));
    if *published {
        spread.cycle_us.set(spread.sum_us.get());
        if spread.sum_us.get() > spread.cycle_max_us.get() {
            spread.cycle_max_us.set(spread.sum_us.get());
        }
    }
    true
}
