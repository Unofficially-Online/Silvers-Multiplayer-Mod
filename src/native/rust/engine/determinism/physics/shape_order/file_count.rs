//! The set of files the builder asked for in synchronous frames, each counted once, and keep's one reference on
//! each (C: sorder_seen_slot, sorder_note).
use x4::Address;
use x4::data::collision_file_cache::proposed::MESH_FILES;

use super::fail;
use super::file_find::lookup;
use super::state::STATE;
use super::types::{ASKED, HELD, KEY_INDEX_MASK, SEEN, SEEN_MULTIPLIER, SEEN_USED_BIT};

/// The set's slot of a file, inserted when new; None when the set is full (three quarters, to keep probes short)
/// (C's sorder_seen_slot).
pub fn find_slot(map: usize, key: u64) -> Option<usize> {
    let entry = (1u64 << SEEN_USED_BIT)
        | (u64::from(map == MESH_FILES) << 32)
        | (((key >> 32) & 0xff) << 24)
        | (key & u64::from(KEY_INDEX_MASK));
    let h = entry.wrapping_mul(SEEN_MULTIPLIER);
    let files = &STATE.files;
    let mut at = (h >> 48) as usize & (SEEN - 1);
    for _ in 0..SEEN {
        let here = files.seen.at(at);
        if here == entry {
            return Some(at);
        }
        if here == 0 {
            if files.files.get() >= (SEEN * 3 / 4) as u64 {
                return None;
            }
            files.seen.set_at(at, entry);
            files.seen_flags.set_at(at, 0);
            files.files.bump();
            return Some(at);
        }
        at = (at + 1) & (SEEN - 1);
    }
    None
}

/// A file the builder got in a synchronous frame, cached or `loaded` now: counted, and held once with keep (C's
/// sorder_note).
pub fn count_file(cache: Address, map: usize, key: u64, loaded: bool) {
    let files = &STATE.files;
    let Some(slot) = find_slot(map, key) else {
        if loaded {
            files.first_loads.bump();
        }
        if files.keep_on.is_set() {
            files.held_full.bump();
        }
        return;
    };
    let mut flags = files.seen_flags.at(slot);
    if loaded {
        if flags & ASKED != 0 {
            files.repeat_loads.bump();
        } else {
            files.first_loads.bump();
        }
    }
    flags |= ASKED;
    files.seen_flags.set_at(slot, flags);
    if files.keep_on.is_set() && flags & HELD == 0 {
        let held = lookup(cache, map, key, true);
        if held < 0 {
            fail(c"hold");
        } else if held != 0 {
            files.seen_flags.set_at(slot, flags | HELD);
            files.held.bump();
        }
    }
}
