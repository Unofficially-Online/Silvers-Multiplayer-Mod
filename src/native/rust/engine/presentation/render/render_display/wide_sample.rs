//! Collect the camera zone first, then its chain's children and the sector's other zones.
use x4::Address;

use super::state::{bump, peak};
use super::types::{Children, FAR_WALK, FAR_ZONE, FAR_ZONES, ITEMS, NEAR_PER, Pass, Pose};
use super::{banks_read, c_api as c, items_sample as items, pose_compute as pose, x4_needs as x};

/// A running session may only repeat its current sampling mode.
pub fn arm(on: i32, started: bool) -> bool {
    if !(0..=2).contains(&on) {
        return false;
    }
    if started {
        return c::wide_on.get() == on;
    }
    c::wide_on.set(on);
    true
}

/// Compare a point in a neighbouring zone to the camera's sector position.
pub fn within(zone: Pose, raw: &[f32], reach: f64) -> bool {
    let point = core::array::from_fn(|i| f64::from(raw[i]));
    let mut d2 = 0.0;
    for j in 0..3 {
        let d = pose::coordinate(zone, point, j) - c::eye_at(j as u32);
        d2 += d * d;
    }
    d2 <= reach * reach
}

/// A NULL vector is empty for all callers except the initial camera-zone walk.
pub fn children(object: Address, bank: u32, list: &mut Children) -> bool {
    let at = x::cache(object, bank).offset(x::CHILDREN);
    *list = Children::default();
    if !c::read_begin(at, &mut list.begin) {
        return false;
    }
    let Some(count) = span(list.begin, at) else {
        return false;
    };
    if !list.begin.is_null() {
        list.count = count;
    }
    true
}

/// The second read is the end pointer, followed by the order and stride checks.
fn span(begin: Address, at: Address) -> Option<u64> {
    let end = c::pointer(at.offset(size_of::<Address>()))?;
    let bytes = end.value().checked_sub(begin.value())?;
    if !bytes.is_multiple_of(size_of::<Address>()) {
        return None;
    }
    Some((bytes / size_of::<Address>()) as u64)
}

/// Read a zone's parent first and reject a mismatch before touching its pose block.
fn zone_pose(zone: Address, bank: u32, required: Option<Address>) -> Option<(Address, Pose)> {
    let cache = x::cache(zone, bank);
    let parent = c::non_null(cache)?;
    if required.is_some_and(|sector| sector != parent) {
        return None;
    }
    let block = c::non_null(cache.offset(x::BLOCK))?;
    let raw = c::sample_pose(block)?;
    pose::finite(&raw).then(|| (parent, pose::decode(&raw)))
}

/// Resolve the sector and its zone list before updating the eye position.
fn sector(bank: u32, index: usize) -> Option<(Address, Children)> {
    let (sector, zone) = zone_pose(c::zone_ptr.get(), bank, None)?;
    let mut list = Children::default();
    if !children(sector, bank, &mut list) {
        return None;
    }
    let camera = pose::decode(&c::raw(index));
    for j in 0..3 {
        c::set_eye(j as u32, pose::coordinate(zone, camera.t, j));
    }
    Some((sector, list))
}

/// Reject the camera zone, distant origins and non-zones before retaining a transform.
fn candidate(at: Address, bank: u32, sector: Address) -> Option<(Address, Pose)> {
    let zone = c::non_null(at)?;
    if zone == c::zone_ptr.get() {
        return None;
    }
    let (_, transform) = zone_pose(zone, bank, Some(sector))?;
    let mut d2 = 0.0;
    for (j, position) in transform.t.iter().enumerate() {
        let d = *position - c::eye_at(j as u32);
        d2 += d * d;
    }
    if d2 > FAR_ZONE * FAR_ZONE || banks_read::is_zone(zone) == 0 {
        return None;
    }
    Some((zone, transform))
}

/// Visit a zone even with a full item table, counting a cap only when a child would be sampled.
fn far_children(pass: Pass, count: &mut u32, zone: Address, transform: Pose) {
    let mut list = Children::default();
    if !children(zone, pass.bank, &mut list) {
        return;
    }
    for i in 0..list.count {
        if *count >= ITEMS {
            bump(&c::far_capped);
            break;
        }
        if let Some(object) = c::pointer(x::child(list.begin, i)) {
            items::child(pass, count, object, zone, Some(transform));
        }
    }
}

/// Retain each eligible zone for the shot layer before reading its children.
pub fn far(pass: Pass, count: &mut u32, index: usize) {
    let Some((sector, mut list)) = sector(pass.bank, index) else {
        bump(&c::far_no_sector);
        return;
    };
    bump(&c::far_samples);
    if list.count > FAR_WALK {
        list.count = FAR_WALK;
        bump(&c::far_capped);
    }
    for i in 0..list.count {
        let Some((zone, transform)) = candidate(x::child(list.begin, i), pass.bank, sector) else {
            continue;
        };
        bump(&c::far_walked);
        let slot = c::far_count.get();
        if slot >= FAR_ZONES {
            bump(&c::far_capped);
            break;
        }
        c::save_zone(slot, zone, &transform);
        c::far_count.set(slot + 1);
        far_children(pass, count, zone, transform);
    }
    peak(&c::far_zones_max, c::far_count.get());
}

/// Walk children of the chain members below the zone, excluding the chain itself.
pub fn near(pass: Pass, count: &mut u32, index: usize) {
    for i in 1..index {
        let member = c::key(i);
        let mut list = Children::default();
        if member.is_null() || !children(member, pass.bank, &mut list) {
            continue;
        }
        if list.count > NEAR_PER {
            list.count = NEAR_PER;
            bump(&c::near_capped);
        }
        for j in 0..list.count {
            if *count >= ITEMS {
                bump(&c::near_capped);
                return;
            }
            let Some(object) = c::non_null(x::child(list.begin, j)) else {
                continue;
            };
            let end = c::camera().count.get() as usize;
            if !(1..end).any(|k| c::key(k) == object) {
                items::child(pass, count, object, member, None);
            }
        }
    }
}

/// Locate the first zone in the camera chain and validate its child vector.
fn camera_zone(bank: u32) -> Option<(usize, Children)> {
    let cam = c::camera();
    let mut i = 1;
    while cam.valid.get() != 0 && i < cam.count.get() as usize && c::zone_ptr.get().is_null() {
        let key = c::key(i);
        if !key.is_null() && banks_read::is_zone(key) != 0 {
            c::zone_ptr.set(key);
            let at = x::cache(key, bank).offset(x::CHILDREN);
            let begin = c::pointer(at)?;
            let count = span(begin, at)?;
            return Some((i, Children { begin, count }));
        }
        i += 1;
    }
    None
}

/// Publish the generation even on a missing zone, leaving previous diagnostic fields untouched.
pub fn sample(bank: u32) -> bool {
    let next = c::generation.get() ^ 1;
    let pass = Pass { bank, next };
    c::hash_table(next).fill(0);
    c::set_count(next, 0);
    c::zone_ptr.set(Address::NULL);
    c::far_count.set(0);
    c::far_items.set(0);
    let Some((index, mut list)) = camera_zone(bank) else {
        bump(&c::zone_missing);
        c::items_valid.set(0);
        c::generation.set(next);
        return false;
    };
    c::items_partial.set(i32::from(list.count > u64::from(ITEMS)));
    if list.count > u64::from(ITEMS) {
        bump(&c::capped);
        list.count = u64::from(ITEMS);
    }
    let mut count = 0;
    for i in 0..list.count {
        if let Some(object) = c::pointer(x::child(list.begin, i)) {
            items::child(pass, &mut count, object, c::zone_ptr.get(), None);
        }
    }
    c::near_items.set(0);
    if c::wide_on.get() != 0 {
        let zone_items = count;
        if c::wide_on.get() == 1 {
            near(pass, &mut count, index);
        }
        c::near_items.set(count - zone_items);
        peak(&c::near_items_max, c::near_items.get());
        let own = count;
        far(pass, &mut count, index);
        c::far_items.set(count - own);
        peak(&c::far_items_max, c::far_items.get());
    }
    c::set_count(next, count);
    c::generation.set(next);
    c::items_valid.set(1);
    peak(&c::items_max, count);
    true
}
