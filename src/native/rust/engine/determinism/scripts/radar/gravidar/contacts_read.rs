//! Copies of a unit's contact vectors: read-only, under the unit's own lock where X4's apply takes it
//! (C's gravidar_read_contacts, gravidar_snapshot_contacts).
use x4::Address;
use x4::data::{active_gravidar_unit, gravidar_scan_entry, gravidar_unit};
use x4::sync::X4Lock;

use super::state::STATE;
use super::types::{CONTACT_LIMIT, ContactsCells, SampleCells};

/// Copy the contact vector at `vector` into `out`: NULL is an absent set (true); false when unreadable,
/// malformed or holding a zero ID; a longer one copied truncated, counted (C's gravidar_read_contacts).
pub fn read_contacts(vector: Address, out: &ContactsCells) -> bool {
    out.present.set(0);
    out.count.set(0);
    out.ids.fill(0);
    if vector.is_null() {
        return true;
    }
    let mut bounds = [0usize; 3];
    if !vector.read_slice(&mut bounds)
        || bounds[1] < bounds[0]
        || bounds[2] < bounds[1]
        || (bounds[0] & 7) != 0
        || ((bounds[1] - bounds[0]) & 7) != 0
        || ((bounds[2] - bounds[0]) & 7) != 0
        || (bounds[0] == 0 && (bounds[1] != 0 || bounds[2] != 0))
    {
        return false;
    }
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
