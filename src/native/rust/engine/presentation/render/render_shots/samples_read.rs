//! Alternate two generations on simulation steps and use the published sample on render-only frames.
use x4::{Address, os};

use super::state::STATE;
use super::types::{GAP, ITEMS, Item, PROBE, PROBE_METRES, RawPose, SNAP_ANGLE, SNAP_POSITION};
use super::{c_api, endpoints_find, shots_find, x4_needs};

/// Compare every lane as bytes, including signed zeros and the fourth lanes.
fn same(a: RawPose, b: RawPose) -> bool {
    a.map(f32::to_bits) == b.map(f32::to_bits)
}

/// Validate the view pointer and all pose bytes before preparing an override or a private draw.
pub fn current(view: Address, item: &Item) -> Option<(Address, RawPose)> {
    let block = c_api::pointer(view.offset(x4_needs::BLOCK))?;
    if block != item.block.get() {
        return None;
    }
    let now = c_api::sample_pose(block)?;
    same(now, item.pose.get()).then_some((block, now))
}

/// Ask for at most one accepted override, copying the three xyz lanes of each row.
fn probe() {
    let items = c_api::generation_items(c_api::generation());
    let mut i = 0;
    while i < c_api::current_count() {
        let item = &items[i as usize];
        i += 1;
        if c_api::live(item.id.get()) != item.object.get() {
            continue;
        }
        let view = c_api::view_cache(item.object.get(), c_api::bank());
        let Some((_, now)) = current(view, item) else {
            continue;
        };
        let mut pose = [0.0; 12];
        for (dst, src) in pose.chunks_exact_mut(3).zip(now.chunks_exact(4)) {
            dst.copy_from_slice(&src[..3]);
        }
        for j in 0..3 {
            pose[j] += (PROBE_METRES * f64::from(now[4 + j])) as f32;
        }
        if c_api::request_override(item.object.get(), &pose) {
            c_api::bump_probe();
            return;
        }
        c_api::bump_probe_refused();
    }
}

/// Require a live object of the expected kind before reading the view and any adjacent-zone transform.
fn sample(item: &Item, object: Address, bank: u32) -> Option<(u64, Address)> {
    let Some(id) = c_api::word(object.offset(x4_needs::ID)).filter(|&id| c_api::live(id) == object) else {
        c_api::bump_dead();
        return None;
    };
    if c_api::vtable(object) != x4_needs::VTABLE {
        c_api::bump_not_bullet();
        return None;
    }
    let view = c_api::view_cache(object, bank);
    let Some(parent) = c_api::pointer(view) else {
        c_api::bump_elsewhere();
        return None;
    };
    let far = if parent != c_api::zone() {
        let Some(zone) = c_api::far_zone(parent) else {
            c_api::bump_elsewhere();
            return None;
        };
        Some(zone)
    } else {
        None
    };
    if !c_api::read_block(view.offset(x4_needs::BLOCK), item)
        || item.block.get().is_null()
        || item.block.get().value() & 15 != 0
        || !c_api::read_pose(item)
        || !c_api::finite(&item.pose.get())
    {
        c_api::bump_no_block();
        return None;
    }
    if let Some(zone) = far {
        if !c_api::within(zone, &item.pose.get()) {
            c_api::bump_elsewhere();
            return None;
        }
        c_api::bump_far();
    }
    Some((id, parent))
}

/// Initialise only the fields reset for an accepted sample, retaining its just-read block and pose.
fn start(item: &Item, object: Address, parent: Address, id: u64) {
    item.object.set(object);
    item.zone.set(parent);
    item.id.set(id);
    item.tick.set(c_api::issued());
    item.first.set(c_api::issued());
    item.seen.set(0);
    item.aimed.set(0);
    item.snap.set(0);
    item.motion.set(0);
    item.own.set(0);
    item.to.set(0);
    item.from.set(0);
    item.to_id.set(0);
    item.from_id.set(0);
    item.dp.set([0.0; 3]);
    item.w.set([0.0; 3]);
}

/// Derive per-step motion only for distinct samples within the allowed gap.
fn motion(item: &Item, previous: &Item) {
    let gap = c_api::issued().wrapping_sub(previous.tick.get());
    if !(1..=GAP).contains(&gap) || same(previous.pose.get(), item.pose.get()) {
        return;
    }
    let a = c_api::pose(&previous.pose.get());
    let b = c_api::pose(&item.pose.get());
    c_api::measure_motion(&a, &b, item);
    for i in 0..3 {
        item.dp.set_at(i, item.dp.at(i) / gap as f64);
        item.w.set_at(i, item.w.at(i) / gap as f64);
    }
    if c_api::norm(&item.dp.get()) > SNAP_POSITION || c_api::norm(&item.w.get()) > SNAP_ANGLE {
        item.snap.set(1);
        c_api::bump_snaps();
    } else {
        item.motion.set(1);
        c_api::bump_moved();
    }
}

/// A parent change invalidates motion even if the old item was seen again with the same ID.
fn carry(item: &Item, object: Address, id: u64, parent: Address) -> bool {
    if c_api::valid() == 0 {
        return false;
    }
    let Some(i) = shots_find::lookup(c_api::generation(), object) else {
        return false;
    };
    let previous = c_api::item(c_api::generation(), i);
    if previous.id.get() == id {
        previous.seen.set(1);
    }
    if previous.id.get() != id || previous.zone.get() != parent {
        c_api::bump_reparented();
        return false;
    }
    item.first.set(previous.first.get());
    item.own.set(previous.own.get());
    item.aimed.set(previous.aimed.get());
    item.from.set(previous.from.get());
    item.to.set(previous.to.get());
    item.from_id.set(previous.from_id.get());
    item.to_id.set(previous.to_id.get());
    motion(item, previous);
    true
}

/// Deduplicate before the capacity check, admitting only fully validated samples.
fn collect(next: u32, bank: u32, items: &[Item]) -> u32 {
    let mut n = 0;
    let mut note = 0;
    while note < c_api::note_count() {
        let object = c_api::note_at(note);
        note += 1;
        if shots_find::lookup(next, object).is_some() {
            continue;
        }
        if n >= ITEMS {
            c_api::bump_capped();
            break;
        }
        let item = &items[n as usize];
        let Some((id, parent)) = sample(item, object, bank) else {
            continue;
        };
        start(item, object, parent, id);
        if !carry(item, object, id, parent) {
            c_api::bump_first();
            endpoints_find::first(item, object);
        }
        if c_api::ahead_count() != 0 && item.motion.get() != 0 && item.aimed.get() == 0 {
            endpoints_find::destination(item);
        }
        shots_find::insert(next, n);
        n += 1;
    }
    n
}

/// On a step frame sample the new generation and measure ended shots before publishing it.
fn step() {
    let start = os::performance_counter();
    let next = c_api::generation() ^ 1;
    let bank = c_api::bank();
    let items = c_api::generation_items(next);
    STATE.hash[next as usize].fill(0);
    c_api::set_count(next, 0);
    if c_api::items_valid() == 0
        || c_api::zone().is_null()
        || c_api::last_tick() != c_api::issued()
        || bank > 1
    {
        c_api::bump_sample_skip();
        c_api::clear_notes();
        c_api::set_valid(0);
        c_api::set_generation(next);
        return;
    }
    c_api::bump_samples();
    let count = collect(next, bank, items);
    if c_api::ahead_count() != 0 && c_api::valid() != 0 {
        let previous = c_api::generation_items(c_api::generation());
        endpoints_find::ends(&previous[..c_api::current_count() as usize]);
    }
    c_api::clear_notes();
    c_api::set_count(next, count);
    c_api::set_generation(next);
    c_api::set_valid(1);
    c_api::set_tick(c_api::issued());
    if u64::from(count) > c_api::items_max() {
        c_api::set_items_max(u64::from(count));
    }
    STATE.sample.last.set(c_api::us(os::performance_counter().wrapping_sub(start)));
    STATE.sample.finish();
}

/// A render-only frame retains the step's notes and may request a probe.
pub fn sample_frame() {
    c_api::set_window(0);
    if c_api::armed() == 0
        || c_api::active_interlocked() == 0
        || c_api::session_active() == 0
        || c_api::display_window() == 0
    {
        if c_api::render_frame() == 0 {
            c_api::clear_notes();
        }
        return;
    }
    c_api::set_window(1);
    c_api::set_offset(c_api::world_offset());
    if c_api::render_frame() != 0 {
        if c_api::mode() == PROBE && c_api::valid() != 0 {
            probe();
        }
        return;
    }
    step();
}
