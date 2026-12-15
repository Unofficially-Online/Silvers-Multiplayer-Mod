//! Bind figure names, select the diagnostic mode and gate the first sample.
use x4::{CText, os, thread};

use super::types::{CARRY, CYCLE, CYCLE_TICKS, FOLLOW, MOVE, OBSERVE, OFF, SLOTS};
use super::{c_api, pins_verify};

/// Only exact mode strings enable the layer.
pub fn parse(text: &[u8]) -> i32 {
    match text {
        b"move" => MOVE,
        b"observe" => OBSERVE,
        b"follow" => FOLLOW,
        b"carry" => CARRY,
        b"cycle" => CYCLE,
        _ => OFF,
    }
}

/// Use the same static text for the status, trace and C fixture.
pub fn name(mode: i32) -> CText {
    CText::of(match mode {
        MOVE => c"move",
        OBSERVE => c"observe",
        FOLLOW => c"follow",
        CARRY => c"carry",
        CYCLE => c"cycle",
        _ => c"off",
    })
}

/// Resolve the probe's alternating display without changing the configured mode.
pub fn now() -> i32 {
    if c_api::mode() != CYCLE {
        return c_api::mode();
    }
    [OBSERVE, MOVE, FOLLOW][(c_api::issued() / CYCLE_TICKS % 3) as usize]
}

/// The unassigned local client uses the first player.
pub fn own() -> u32 {
    if c_api::capture_slot() != 0 { c_api::capture_slot() } else { 1 }
}

/// Stage three yields every named figure, including a named local slot.
pub fn claims(id: u64) -> bool {
    id != 0 && (1..=SLOTS).any(|slot| c_api::figure_id(slot) == id)
}

/// Keep the first failure reason while counting every failure.
pub fn fail(why: CText) -> bool {
    if c_api::no_reason() != 0 {
        c_api::set_why(why);
    }
    c_api::set_stage(CText::of(c"failed"));
    c_api::count_failure();
    false
}

/// Arm without touching the image. Only the existing mode can be confirmed after start.
pub fn arm(mode: i32, started: bool) -> bool {
    if !matches!(mode, MOVE | FOLLOW | CARRY | OBSERVE | CYCLE) {
        return false;
    }
    if started {
        return c_api::armed() != 0 && c_api::mode() == mode;
    }
    if (mode != OBSERVE && (c_api::motion_mode() == 0 || c_api::camera_mode() == 0))
        || c_api::pins_checked() < 0
    {
        c_api::set_stage(CText::of(c"refused"));
        return false;
    }
    c_api::set_mode(mode);
    c_api::set_armed(1);
    c_api::set_pending(1);
    c_api::set_pivot(0);
    c_api::set_restored(1);
    c_api::set_stage(CText::of(c"pending"));
    c_api::set_why(CText::of(c"-"));
    c_api::clear_failures();
    c_api::clear_items();
    c_api::clear_floor_rooms();
    c_api::set_walk_on(i32::from(mode != OBSERVE));
    if mode != OBSERVE {
        c_api::install_claims();
    }
    c_api::exchange_active(0);
    true
}

/// Allocate the diagnostic ring once and keep it across sessions.
pub fn rows(started: bool) -> i32 {
    if c_api::armed() == 0 {
        return 0;
    }
    if started {
        return c_api::rows_on();
    }
    if c_api::has_ring() == 0 {
        c_api::allocate_ring();
    }
    if c_api::has_ring() == 0 {
        return 0;
    }
    c_api::set_rows_on(1);
    1
}

/// Set or clear the single runtime ID for a named player.
pub fn figure(slot: u32, id: u64) -> bool {
    if c_api::armed() == 0 || !(1..=SLOTS).contains(&slot) {
        return false;
    }
    c_api::replace_id(slot, id);
    true
}

/// Only the first pending check validates the image and sets the trace time origin.
pub fn check() -> bool {
    if c_api::armed() == 0 {
        return true;
    }
    if c_api::pending() != 0 {
        c_api::set_pending(0);
        if c_api::base().is_null() || c_api::display_pins() == 0 || !pins_verify::pins() {
            return fail(CText::of(c"pins"));
        }
        c_api::set_start(c_api::qpc());
        c_api::set_stage(CText::of(c"armed"));
        c_api::exchange_active(1);
    }
    c_api::failures_interlocked() == 0
}

/// Disable walking even when unarmed and wait only for another drawing thread.
pub fn restore() {
    c_api::exchange_active(0);
    c_api::set_pending(0);
    c_api::set_walk_on(0);
    if c_api::armed() == 0 {
        return;
    }
    for _ in 0..200 {
        if c_api::open() == 0 || os::thread_id() == c_api::open_thread() {
            break;
        }
        thread::sleep(1);
    }
    c_api::set_restored(i32::from(c_api::open() == 0 && c_api::swap_count() == 0));
    if c_api::failed() == 0 {
        c_api::set_stage(CText::of(c"stopped"));
    }
}
