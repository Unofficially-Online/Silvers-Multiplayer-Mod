//! Move whole zone groups and translate the neighbour indices that refer to them.
use x4::Address;
use x4::data::gravidar_zone_group::proposed::{KEY, NEIGHBOURS};

use super::c_api as c;
use super::entries_find::{groups, vector};
use super::keys_order::{gather, order};
use super::state::{add, refuse, table};
use super::types::{GROUP, GROUPS, PLANS, PRIME, SCRATCH, SECTORS, Sorted};

/// The restore check hashes each zone pointer as one word.
fn zones_hash(begin: Address, count: usize) -> u64 {
    (0..count).fold(0xcbf2_9ce4_8422_2325, |hash, i| {
        let zone = begin.offset(i * GROUP).offset(KEY.offset).load_plain::<u64>();
        (hash ^ zone).wrapping_mul(PRIME)
    })
}

/// Translate in place. A bad index stops the walk without undoing earlier writes.
fn remap(begin: Address, count: usize, map: impl Fn(usize) -> u32) -> bool {
    for i in 0..count {
        let Some([start, end]) = vector(begin.offset(i * GROUP).offset(NEIGHBOURS), 8, SCRATCH) else {
            return false;
        };
        for word in (start..end).step_by(8) {
            let at = Address::new(word);
            let old = at.load_plain::<u64>();
            if old >= count as u64 {
                return false;
            }
            at.store_plain(u64::from(map(old as usize)));
        }
    }
    true
}

/// Read the permutation and build its inverse for the neighbour lists.
fn rank(first: usize, count: usize) {
    let perm = table(&c::perm);
    let rank = table(&c::rank);
    for i in 0..count {
        rank.set_at(perm.at(first + i) as usize, i as u32);
    }
}

/// Sort only the records whose zone order actually changes. Save each inverse range as it succeeds.
pub fn sort_record(record: Address, index: usize, plans: bool) -> bool {
    let Some([begin, end]) = groups(record) else {
        return false;
    };
    let count = (end - begin) / GROUP;
    if count < 2 {
        return true;
    }
    let first = c::perm_used.get() as usize;
    if count > SCRATCH || c::sorted_count.get() as usize == SECTORS || first + count > GROUPS {
        return refuse(c"sort_capacity");
    }
    let live = Address::new(begin);
    if !gather(live, count) {
        return refuse(c"sort_zone");
    }
    let plan = (plans && index < PLANS).then_some(index);
    let Some(moved) = order(plan, first, count) else {
        return false;
    };
    if moved == 0 {
        return true;
    }
    rank(first, count);
    let zones = zones_hash(live, count);
    if !remap(live, count, |i| table(&c::rank).at(i)) {
        return refuse(c"sort_neighbours");
    }
    for i in 0..count {
        let old = table(&c::perm).at(first + i) as usize;
        c::snapshot(i * GROUP, live.offset(old * GROUP), GROUP);
    }
    c::replace(live, count * GROUP);
    let slot = c::sorted_count.get();
    c::sorted_count.set(slot + 1);
    table(&c::sorted).set_at(
        slot as usize,
        Sorted { record: record.value(), begin, end, zones, first: first as u32, count: count as u32 },
    );
    c::perm_used.set(first as u32 + count as u32);
    add(&c::moved, u64::from(moved));
    add(&c::sectors, 1);
    true
}

/// Reverse a completed sort from the current group contents, then check the zone pointer digest.
pub fn undo(saved: Sorted) -> bool {
    if groups(Address::new(saved.record)) != Some([saved.begin, saved.end]) {
        return false;
    }
    let begin = Address::new(saved.begin);
    let count = saved.count as usize;
    let old = |i: usize| table(&c::perm).at(saved.first as usize + i);
    for i in 0..count {
        c::snapshot(old(i) as usize * GROUP, begin.offset(i * GROUP), GROUP);
    }
    c::replace(begin, count * GROUP);
    remap(begin, count, old) && zones_hash(begin, count) == saved.zones
}
