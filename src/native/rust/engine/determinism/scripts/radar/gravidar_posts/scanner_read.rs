//! The pieces both notes share: the scanner's own scan entry and its group, and the edge items' keys.
use x4::data::{gravidar, gravidar_scan_entry as entry_field};
use x4::{Address, image};

use super::c_api;
use super::entries_read::{flags, scanner_of, word_u32};
use super::keys_resolve::key;
use super::state::{FOUND, GROUP_BYTES, NO_SCANNER, PostRow, STATE, Scanner, count};

/// The scanner's own scan entry into the row: position, range, factor, size, visibility, flags. None when the
/// entry is unreadable (counted as a failure; the scanner stays zero).
pub fn read_scanner(result: Address, r: &mut PostRow, own: &mut [u8]) -> Option<Scanner> {
    if !result.read_into(own) {
        count(&STATE.failures);
        return None;
    }
    let a = scanner_of(own);
    for (slot, value) in r.pos.iter_mut().zip(a.pos) {
        *slot = value.to_bits();
    }
    r.range = a.range.to_bits();
    r.factor = a.factor.to_bits();
    r.size = a.size.to_bits();
    r.visibility = word_u32(own, entry_field::proposed::VISIBILITY);
    r.flags = flags(own);
    Some(a)
}

/// The scanner's sector group: (groups of the sector, its group, wide); None without one.
pub fn home(entry_read: bool, result: Address) -> Option<([usize; 2], u32, u32)> {
    if !entry_read {
        return None;
    }
    let worker = image::read_global::<Address>(&gravidar::global::INSTANCE)?;
    let mut groups = [0usize; 2];
    let (mut group, mut wide) = (0u32, 0u32);
    let found = c_api::gwide_entry_home(worker, result, &mut groups, &mut group, &mut wide);
    if found.is_null() { None } else { Some((groups, group, wide)) }
}

/// Puts the home into the row.
pub fn set_home(r: &mut PostRow, groups: [usize; 2], group: u32, wide: u32) {
    r.state |= FOUND;
    r.group = group;
    r.wide = wide as u8;
    r.groups = ((groups[1] - groups[0]) / GROUP_BYTES) as u32;
}

/// The edge items' keys.
pub fn key_edges(r: &mut PostRow) {
    for i in 0..r.edges as usize {
        let keyed = key(r.edge[i].runtime);
        r.edge[i].key = keyed.key;
        r.edge[i].klass = keyed.klass;
        r.edge[i].class_rva = keyed.class_rva;
    }
}

/// A fresh scanner.
pub fn no_scanner() -> Scanner {
    NO_SCANNER
}
