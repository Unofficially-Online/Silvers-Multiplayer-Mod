//! Resolve a zone group or scan entry to its record, preserving the worker's vector traversal order.
use x4::Address;
use x4::data::{component, gravidar, gravidar_scan_entry, gravidar_sector_entry, gravidar_zone_group};

use super::c_api as c;
use super::types::{ENTRY, GROUP, GROUPS_MAX, RECORD, RECORDS_MAX};

/// A successful search returns both group bounds and the matching location.
pub struct Home {
    /// Sector record that owns the matching group.
    pub record: Address,
    /// Begin and exclusive end of its group vector.
    pub groups: [usize; 2],
    /// Zero-based group position within that vector.
    pub index: u32,
    /// One for a wide-list hit, zero for a near-list hit or a group lookup.
    pub wide: u32,
}

/// Validate the two words after the single guarded read into the caller's buffer.
pub fn valid(bounds: [usize; 2], stride: usize, limit: usize) -> bool {
    let Some(bytes) = bounds[1].checked_sub(bounds[0]) else {
        return false;
    };
    bytes.is_multiple_of(stride) && bytes / stride <= limit
}

/// The native vectors permit a zero begin when the remaining shape checks pass.
pub fn vector(at: Address, stride: usize, limit: usize) -> Option<[usize; 2]> {
    let bounds = at.read::<[usize; 2]>()?;
    valid(bounds, stride, limit).then_some(bounds)
}

/// The worker's complete sector records.
pub fn records(worker: Address) -> Option<[usize; 2]> {
    vector(worker.offset(gravidar::SECTOR_LIST), RECORD, RECORDS_MAX)
}

/// The groups within this sector record.
pub fn groups(record: Address) -> Option<[usize; 2]> {
    vector(record.offset(gravidar_sector_entry::GROUPS), GROUP, GROUPS_MAX)
}

/// A list holds at most sixteen scan entries per allowed group.
pub fn entries(list: Address) -> Option<[usize; 2]> {
    vector(list, ENTRY, GROUPS_MAX * 16)
}

/// Only a pointer to the beginning of a full record counts as a member.
fn position([begin, end]: [usize; 2], pointer: usize, stride: usize) -> Option<u32> {
    let offset = pointer.checked_sub(begin)?;
    (pointer < end && offset.is_multiple_of(stride)).then_some((offset / stride) as u32)
}

/// The hint is useful only if this record still owns the group.
fn holds(record: usize, group: Address) -> Option<Home> {
    let record = Address::new(record);
    let groups = groups(record)?;
    let index = position(groups, group.value(), GROUP)?;
    Some(Home { record, groups, index, wide: 0 })
}

/// Try the hint first. On failure restart at the first record, including the hinted record.
pub fn record_of(worker: Address, group: Address) -> Option<Home> {
    if worker.is_null() {
        return None;
    }
    let bounds @ [begin, end] = records(worker)?;
    let hint = c::hint.get();
    if position(bounds, hint, RECORD).is_some()
        && let Some(home) = holds(hint, group)
    {
        return Some(home);
    }
    for record in (begin..end).step_by(RECORD) {
        if let Some(home) = holds(record, group) {
            c::hint.set(record);
            return Some(home);
        }
    }
    None
}

/// Match the sector before inspecting any group. Near precedes wide, and a bad list is skipped.
fn find_in_record(record: Address, sector: u64, entry: Address) -> Option<Home> {
    let object = record.offset(gravidar_sector_entry::proposed::SECTOR.offset).read::<Address>()?;
    if object.is_null() || object.offset(component::RUNTIME_ID.offset).read::<u64>()? != sector {
        return None;
    }
    let groups @ [begin, end] = groups(record)?;
    for (index, at) in (begin..end).step_by(GROUP).enumerate() {
        for (wide, offset) in [gravidar_zone_group::NEAR, gravidar_zone_group::WIDE].into_iter().enumerate() {
            let Some(list) = entries(Address::new(at).offset(offset)) else {
                continue;
            };
            if position(list, entry.value(), ENTRY).is_some() {
                return Some(Home { record, groups, index: index as u32, wide: wide as u32 });
            }
        }
    }
    None
}

/// Gravidar posts supplies a scan entry whose second component ID identifies its sector.
pub fn entry_home(worker: Address, entry: Address) -> Option<Home> {
    if worker.is_null() || entry.is_null() {
        return None;
    }
    let sector = entry.offset(gravidar_scan_entry::proposed::COMPONENT_ID).read::<u64>()?;
    if sector == 0 {
        return None;
    }
    let [begin, end] = records(worker)?;
    (begin..end).step_by(RECORD).find_map(|at| find_in_record(Address::new(at), sector, entry))
}
