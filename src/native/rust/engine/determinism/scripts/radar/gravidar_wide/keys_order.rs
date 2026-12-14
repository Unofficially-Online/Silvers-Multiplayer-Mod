//! Sort by class, then key. A tie is a refusal even when the two zones are unnamed.
use x4::data::{component, gravidar_zone_group};
use x4::guard::{self, Filter};
use x4::{Address, CText};

use super::c_api as c;
use super::plans_cache;
use super::state::{add, table};
use super::types::{GROUP, NONE, PRIME};

/// The volatile gather callback reads the zone pointer and runtime ID under one outer fault filter.
pub fn gather_raw(groups: Address, count: usize, out: Address) -> bool {
    for index in 0..count {
        let key = groups.offset(index * GROUP).offset(gravidar_zone_group::proposed::KEY.offset);
        let zone = key.load_plain::<Address>();
        if zone.is_null() {
            return false;
        }
        let id = zone.offset(component::RUNTIME_ID.offset).load_plain::<u64>();
        out.offset(index * size_of::<u64>()).store_plain(id);
        if id == 0 {
            return false;
        }
    }
    true
}

/// Convert only access violations and guard-page faults into an unavailable zone.
pub fn gather(groups: Address, count: usize) -> bool {
    guard::catch(Filter::AccessOrGuardPage, || c::gather(groups, count as u32) != 0).unwrap_or(false)
}

/// The test override has the same fallback as the identity registry when it supplies no key.
pub fn key_of(runtime: u64) -> (u64, u32) {
    let mut class = NONE;
    let key = c::identity_key(runtime, &mut class);
    if key == 0 { (runtime, NONE) } else { (key, class) }
}

/// Unnamed zones are counted separately and leave the order hash alone.
pub fn hash_named(class: u8, key: impl FnOnce() -> u64) {
    if u32::from(class) != NONE {
        let word = (u64::from(class) << 62) ^ key();
        c::order_hash.set((c::order_hash.get() ^ word).wrapping_mul(PRIME));
    }
}

/// Class and key are ordered in the same direction.
fn before(a: u32, b: u32) -> bool {
    let classes = table(&c::classes);
    let keys = table(&c::keys);
    let (a, b) = (a as usize, b as usize);
    match classes.at(a).cmp(&classes.at(b)) {
        core::cmp::Ordering::Equal => keys.at(a) < keys.at(b),
        order => order.is_lt(),
    }
}

/// Stable insertion sort of original indices, then a strict-order check in digest order.
fn sort(perm: &mut [u32]) -> Option<u32> {
    for i in 1..perm.len() {
        let old = perm[i];
        let mut j = i;
        while j != 0 && before(old, perm[j - 1]) {
            perm[j] = perm[j - 1];
            j -= 1;
        }
        perm[j] = old;
    }
    let mut moved = 0;
    for (i, &old) in perm.iter().enumerate() {
        if i != 0 && !before(perm[i - 1], old) {
            c::set_stage(CText::of(c"sort_collision"));
            return None;
        }
        hash_named(table(&c::classes).at(old as usize), || table(&c::keys).at(old as usize));
        moved += u32::from(i != old as usize);
    }
    Some(moved)
}

/// Reuse a validated permutation or rebuild it from the current runtime IDs.
pub fn order(plan: Option<usize>, first: usize, count: usize) -> Option<u32> {
    if let Some(moved) = plan.and_then(|i| plans_cache::reuse(i, first, count)) {
        return Some(moved);
    }
    let mut unnamed = 0u32;
    let perm = table(&c::perm);
    for i in 0..count {
        let (key, class) = key_of(table(&c::now_runtime).at(i));
        table(&c::keys).set_at(i, key);
        table(&c::classes).set_at(i, class as u8);
        perm.set_at(first + i, i as u32);
        unnamed += u32::from(class == NONE);
    }
    add(&c::unmapped, u64::from(unnamed));
    add(&c::unnamed_now, u64::from(unnamed));
    let moved = perm.with_mut(|slots| sort(&mut slots[first..first + count]))?;
    if let Some(index) = plan {
        plans_cache::save(index, first, count, moved, unnamed);
    }
    Some(moved)
}
