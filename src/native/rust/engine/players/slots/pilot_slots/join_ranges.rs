//! The runtime ID ranges of the steps that build P_k, for a joiner to replay (players/slots/pilot_join.h).
//! With native_gate_runtime_ids in set mode the registry's head is a plain counter on the allocating thread,
//! so [before, after) of each step is the same on every client; 0 when runtime IDs are not in set mode.
use x4::data::id_registry;
use x4::sync::X4Lock;

use super::c_api;
use super::types::{PLAYER_SLOTS, STEPS};

/// The registry's head, read under the registry's own lock; 0 without the set mode or before X4 made the map
/// (C's pjoin_head).
pub fn head() -> u32 {
    let map = c_api::set_mode_map();
    if map.is_null() {
        return 0;
    }
    X4Lock::at(map.offset(id_registry::proposed::LOCK))
        .plain(|| map.offset(id_registry::proposed::HEAD).load_plain::<u32>())
}

/// The head before (`after` false) or after slot k's step, kept for the join package (C's pjoin_mark).
pub fn mark(k: u32, step: u32, after: bool) {
    if (2..=PLAYER_SLOTS).contains(&k) && step < STEPS {
        c_api::range_set(k, step, u32::from(after), head());
    }
}
