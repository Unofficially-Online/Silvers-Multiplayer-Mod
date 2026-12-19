//! Copies of a unit's contact vectors: read-only, under the unit's own lock where X4's apply takes it
//! (C's gravidar_read_contacts, gravidar_snapshot_contacts).
use x4::Address;
use x4::data::{active_gravidar_unit, gravidar_scan_entry, gravidar_unit};
use x4::sync::X4Lock;

use super::state::STATE;
use super::types::{CONTACT_LIMIT, ContactsCells, SampleCells};

/// The begin, end and capacity words of the (non-NULL) contact vector at `vector`; None when unreadable or
/// malformed: out of order, not 8-byte IDs, or a NULL begin with an end or capacity (C's gravidar_vector_bounds).
fn vector_bounds(vector: Address) -> Option<[usize; 3]> {
    let mut bounds = [0usize; 3];
    let ok = vector.read_slice(&mut bounds)
        && bounds[1] >= bounds[0]
        && bounds[2] >= bounds[1]
        && (bounds[0] & 7) == 0
        && ((bounds[1] - bounds[0]) & 7) == 0
        && ((bounds[2] - bounds[0]) & 7) == 0
        && (bounds[0] != 0 || (bounds[1] == 0 && bounds[2] == 0));
    if ok { Some(bounds) } else { None }
}

/// The sorted contact vector at `vector` in place: first ID's address, count (caller holds the unit's lock);
/// None: empty, misshapen, first or last ID unreadable or 0 (C's gravidar_contact_span).
pub fn contact_span(vector: Address) -> Option<(Address, usize)> {
    let bounds = vector_bounds(vector)?;
    let count = (bounds[1] - bounds[0]) / 8;
    if count == 0 {
        return None;
    }
    let first = Address::new(bounds[0]);
    match (first.read::<u64>(), first.offset((count - 1) * 8).read::<u64>()) {
        (Some(low), Some(high)) if low != 0 && high != 0 => Some((first, count)),
        _ => None,
    }
}

/// Copy the contact vector at `vector` into `out`: NULL is an absent set (true); false when unreadable,
/// malformed or holding a zero ID; a longer one copied truncated, counted (C's gravidar_read_contacts).
pub fn read_contacts(vector: Address, out: &ContactsCells) -> bool {
    out.present.set(0);
    out.count.set(0);
    out.ids.fill(0);
    if vector.is_null() {
        return true;
    }
    let Some(bounds) = vector_bounds(vector) else {
        return false;
    };
    // A crowded unit of a watched row is shown truncated; it does not stop the gate.
    let real = ((bounds[1] - bounds[0]) / 8) as u64;
    if real > CONTACT_LIMIT as u64 {
        STATE.contacts_truncated.bump();
    }
    let count = if real > CONTACT_LIMIT as u64 { CONTACT_LIMIT } else { real as usize };
    if count != 0 && !out.ids.with_mut(|ids| Address::new(bounds[0]).read_slice(&mut ids[..count])) {
        return false;
    }
    if (0..count).any(|i| out.ids.at(i) == 0) {
        return false;
    }
    out.present.set(1);
    out.count.set(count as u32);
    true
}

/// The set number of a stage: the old sets (before) or the applied ones (after).
fn stage_set(after: bool, before_set: usize, after_set: usize) -> usize {
    if after { after_set } else { before_set }
}

/// The unit's sets (before: the unit's two and the entry's two; after: the unit's two and the two added)
/// into `sample`, the unit's reads under its lock, nothing changed (C's gravidar_snapshot_contacts).
pub fn snapshot_contacts(sample: &SampleCells, unit: Address, result: Address, after: bool) -> bool {
    let lock = X4Lock::at(unit.offset(gravidar_unit::LOCK));
    let mut ok = lock.plain(|| {
        let Some(secondary) = unit.offset(active_gravidar_unit::SECOND_CONTACTS).read::<usize>() else {
            return false;
        };
        let mut ok = read_contacts(
            unit.offset(active_gravidar_unit::CONTACTS),
            &sample.contacts[stage_set(after, 0, 4)],
        ) && read_contacts(Address::new(secondary), &sample.contacts[stage_set(after, 1, 5)]);
        if after {
            ok = ok && {
                match unit.offset(active_gravidar_unit::ADDED_SECONDARY_CONTACTS).read::<usize>() {
                    None => false,
                    Some(added) => {
                        read_contacts(unit.offset(active_gravidar_unit::ADDED_CONTACTS), &sample.contacts[6])
                            && read_contacts(Address::new(added), &sample.contacts[7])
                    }
                }
            };
        }
        ok
    });
    if !after {
        ok = ok
            && !result.is_null()
            && read_contacts(result.offset(gravidar_scan_entry::CONTACTS), &sample.contacts[2])
            && read_contacts(result.offset(gravidar_scan_entry::SECOND_CONTACTS), &sample.contacts[3]);
    }
    ok
}
