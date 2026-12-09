//! Check mode: what a quiet entry must still be after X4's call, taken under the entry's lock and compared
//! (C's qc_state, qc_walk, qc_state_same).
use x4::Address;
use x4::sync::X4Lock;

use super::c_api;
use super::types::{EntrySnapshot, KEYS, WALK_DEPTH};

/// Walk the entry's map in order from `node`: left, the node's key, right; at most WALK_DEPTH deep (C's qc_walk).
fn map_walk(node: Address, snapshot: &mut EntrySnapshot, depth: u32) {
    if node.is_null() || depth > WALK_DEPTH {
        return;
    }
    map_walk(node.offset(c_api::NODE_LEFT).load_plain::<Address>(), snapshot, depth + 1);
    if (snapshot.keys as usize) < KEYS {
        snapshot.key[snapshot.keys as usize] = node.offset(c_api::NODE_KEY).load_plain::<usize>();
    }
    snapshot.keys += 1;
    map_walk(node.offset(c_api::NODE_RIGHT).load_plain::<Address>(), snapshot, depth + 1);
}

/// The entry's zone word, its two maps' sizes and its map's keys, under its lock (C's qc_state; C fills the
/// caller's record as it reads, this returns it whole).
pub fn entry_snapshot(entry: Address) -> EntrySnapshot {
    let mut snapshot = EntrySnapshot::empty();
    X4Lock::at(entry.offset(c_api::ENTRY_LOCK)).plain(|| {
        snapshot.zone = entry.offset(c_api::ENTRY_ZONE).load_plain::<usize>();
        snapshot.count = entry.offset(c_api::ENTRY_COUNT).load_plain::<u64>();
        snapshot.count2 = entry.offset(c_api::ENTRY_MAP2 + c_api::MAP2_COUNT).load_plain::<u64>();
        let root = entry.offset(c_api::ENTRY_MAP + c_api::MAP_ROOT).load_plain::<Address>();
        map_walk(root, &mut snapshot, 0);
    });
    snapshot
}

/// The two records say the same entry (C's qc_state_same: the kept keys only).
pub fn snapshots_same(a: &EntrySnapshot, b: &EntrySnapshot) -> bool {
    if a.zone != b.zone || a.count != b.count || a.count2 != b.count2 || a.keys != b.keys {
        return false;
    }
    (0..(a.keys as usize).min(KEYS)).all(|i| a.key[i] == b.key[i])
}
