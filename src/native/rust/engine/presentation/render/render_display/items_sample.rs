//! Object identity, motion over two generations and clearance for own-ship prediction.
use x4::{Address, image};

use super::state::bump;
use super::types::{HASH, HASH_BITS, ITEMS, Item, Pass, Pose, SNAP_POSITION};
use super::{c_api as c, pose_compute as pose, wide_sample, x4_needs as x};

/// Conservative radius around a station origin.
pub const STATION: f64 = 12000.0;
/// Conservative radius around build storage.
pub const STORAGE: f64 = 6000.0;
/// Conservative radius around an extra-large ship.
pub const XL: f64 = 2500.0;
/// Conservative radius around a large ship.
pub const LARGE: f64 = 1500.0;

/// Invalidate both generations and the neighbouring zone list.
pub fn reset() {
    c::items_valid.set(0);
    c::set_count(1, 0);
    c::set_count(0, 0);
    c::far_items.set(0);
    c::far_count.set(0);
}

/// Choose the class radius using the vtable's original build coordinates.
pub fn reach(vtable: u32) -> f64 {
    match vtable {
        x::STATION => STATION,
        x::STORAGE => STORAGE,
        x::XL => XL,
        x::LARGE => LARGE,
        _ => 0.0,
    }
}

/// Test the last complete camera zone sample. Minus one asks the caller to cap its lead.
pub fn clear(zone: Address, own: Address, at: &[f64], lead: f64) -> i32 {
    if c::items_valid.get() == 0
        || c::items_partial.get() != 0
        || zone.is_null()
        || zone != c::zone_ptr.get()
        || c::base().is_null()
        || !lead.is_finite()
        || lead < 0.0
    {
        return -1;
    }
    let generation = c::generation.get();
    let mut i = 0;
    while i < c::count_at(c::generation.get()) {
        let item = c::item(generation, i);
        i += 1;
        if item.object.get() == own || item.parent.get() != zone {
            continue;
        }
        let Some(vt) = c::pointer(item.object.get()) else {
            continue;
        };
        if vt < c::base() || vt >= image::address(x::END) {
            continue;
        }
        let radius = reach(image::rva900_of(vt) as u32);
        if radius <= 0.0 {
            continue;
        }
        let mut d2 = 0.0;
        for (k, &position) in at.iter().enumerate() {
            let d = f64::from(item.pose.at(k)) - position;
            d2 += d * d;
        }
        if d2 < (radius + lead) * (radius + lead) {
            return 0;
        }
    }
    1
}

/// Drop four alignment bits before the wrapping multiplicative hash.
pub fn slot(object: Address) -> usize {
    let product = ((object.value() as u64) >> 4).wrapping_mul(0x9e37_79b9_7f4a_7c15);
    (product >> (64 - HASH_BITS)) as usize
}

/// Search consecutive one-based references, stopping at the first empty slot.
pub fn lookup(generation: u32, object: Address) -> Option<u32> {
    let table = c::hash_table(generation);
    let mut position = slot(object);
    for _ in 0..HASH {
        let index = table.at(position).checked_sub(1)?;
        if c::item(generation, index).object.get() == object {
            return Some(index);
        }
        position = (position + 1) & (HASH - 1);
    }
    None
}

/// Insert in sampling order. The table has twice as many slots as the sample limit.
pub fn insert(generation: u32, index: u32) {
    let mut position = slot(c::item(generation, index).object.get());
    let table = c::hash_table(generation);
    while table.at(position) != 0 {
        position = (position + 1) & (HASH - 1);
    }
    table.set_at(position, index + 1);
}

/// Carry the ship classification across a matching ID, even on a change of parent.
fn previous(item: &Item, old: &Item) {
    let changed = old.pose.load().map(f32::to_bits) != item.pose.load().map(f32::to_bits);
    if old.id.get() == item.id.get() {
        item.other.set(old.other.get());
        item.ahead.set(old.ahead.get());
        item.fresh.set(0);
    }
    if old.id.get() != item.id.get() || old.parent.get() != item.parent.get() {
        bump(&c::reparented);
        return;
    }
    if !changed && (old.motion.get() == 0 || old.snap.get() != 0) {
        return;
    }
    let a = pose::decode(&old.pose.load());
    let b = pose::decode(&item.pose.load());
    if old.motion.get() != 0 && old.snap.get() == 0 {
        pose::error(a, old.dp.get(), old.w.get(), b, c::metres(false), c::radians(false));
    }
    if changed {
        let (dp, w) = pose::motion(a, b);
        item.dp.set(dp);
        item.w.set(w);
        item.motion.set(1);
        if pose::snapped(dp, w, SNAP_POSITION) {
            item.snap.set(1);
            bump(&c::snaps);
        } else {
            item.moved.set(1);
        }
    }
}

/// Append a validated child, preserving partial reads in the next free slot on failure.
pub fn child(pass: Pass, count: &mut u32, object: Address, parent: Address, far: Option<Pose>) -> bool {
    if object.is_null() || *count >= ITEMS {
        return false;
    }
    let item = c::item(pass.next, *count);
    let cache = x::cache(object, pass.bank);
    if !c::read_parent(item, cache)
        || item.parent.get() != parent
        || !c::read_block(item, cache.offset(x::BLOCK))
        || !x::aligned(item.block.get())
        || !c::read_pose(item)
        || !pose::finite(&item.pose.load())
        || !c::read_id(item, object.offset(x::ID))
    {
        return false;
    }
    if let Some(zone) = far
        && !wide_sample::within(zone, &item.pose.load(), super::types::FAR)
    {
        bump(&c::far_beyond);
        return false;
    }
    item.object.set(object);
    item.other.set(0);
    item.snap.set(0);
    item.moved.set(0);
    item.motion.set(0);
    item.fresh.set(1);
    item.ahead.set(0);
    if c::items_valid.get() != 0
        && let Some(index) = lookup(c::generation.get(), object)
    {
        previous(item, c::item(c::generation.get(), index));
    }
    insert(pass.next, *count);
    *count += 1;
    true
}
