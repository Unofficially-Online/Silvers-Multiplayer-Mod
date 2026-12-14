//! Finding the started scanners in the manager's sources map that hold another zone than the player's.
use x4::Address;
use x4::data::{adjacent_zone_scanner as scanner, ui_message_manager as manager};

use super::manager_read;
use super::state::STATE;
use super::types::{NODES, SCANNERS, SOURCE_BYTES, SOURCES_SPAN_BYTES};

/// The scanners a pass rescans: the source and the zone it held, in the map's order (the first SCANNERS).
pub struct Found {
    /// Sources whose slot 570 is the scanner's (C's `found`).
    pub scanners_seen: u32,
    /// How many of `scanners` / `from` are filled (C's `count`).
    pub count: usize,
    /// The scanners to rescan.
    pub scanners: [Address; SCANNERS],
    /// The zone each held.
    pub from: [Address; SCANNERS],
}

/// Whether the source at `source` is a scanner: its vtable's slot 570 is the rescan entry pins keep.
fn is_scanner(source: Address) -> bool {
    let Some(vtable) = source.read::<Address>() else {
        return false;
    };
    if vtable.is_null() {
        return false;
    }
    vtable.offset(scanner::slot::SET_PLAYER.offset()).read::<Address>() == Some(STATE.scan.get())
}

/// The zone a started scanner holds; None not started or unreadable.
fn held_zone(source: Address) -> Option<Address> {
    let started = source.offset(scanner::STARTED).read::<u8>()?;
    if started == 0 {
        return None;
    }
    source.offset(scanner::ZONE).read::<Address>()
}

/// Walks the manager's map: the started scanners not on `zone` (every one when `force`); None when a node or its
/// sources are unreadable or the walk passes its bounds (C's `unreadable` return in phz_scope_pass).
pub fn find(manager_object: Address, zone: Address, force: bool) -> Option<Found> {
    let mut found = Found {
        scanners_seen: 0,
        count: 0,
        scanners: [Address::NULL; SCANNERS],
        from: [Address::NULL; SCANNERS],
    };
    let mut node = manager_object.offset(manager::proposed::SOURCES_FIRST).read::<Address>()?;
    let header = manager_object.offset(manager::proposed::SOURCES_HEADER);
    let mut n = 0;
    while !node.is_null() && node != header {
        if n >= NODES {
            return None;
        }
        let begin = node.offset(manager::proposed::NODE_SOURCES_BEGIN).read::<Address>()?;
        let end = node.offset(manager::proposed::NODE_SOURCES_END).read::<Address>()?;
        if end < begin || end.value() - begin.value() > SOURCES_SPAN_BYTES {
            return None;
        }
        let mut at = begin;
        while at < end {
            visit(at, zone, force, &mut found);
            at = at.offset(SOURCE_BYTES);
        }
        node = manager_read::next(node);
        n += 1;
    }
    Some(found)
}

/// One entry of a node's sources vector: counted when a scanner, kept when started on another zone (or forced).
fn visit(at: Address, zone: Address, force: bool, found: &mut Found) {
    let source = match at.read::<Address>() {
        Some(source) if !source.is_null() => source,
        _ => return,
    };
    if !is_scanner(source) {
        return;
    }
    found.scanners_seen += 1;
    let Some(held) = held_zone(source) else {
        return;
    };
    if held == zone && !force {
        return;
    }
    if found.count < SCANNERS {
        found.scanners[found.count] = source;
        found.from[found.count] = held;
        found.count += 1;
    }
}
