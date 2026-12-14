//! At the stop: each swapped entry back to X4's shot function; installed ends only when all are back (C's
//! wfire_restore).
use super::c_api;
use super::entries_install::{entry_swap, x4_entry_value};
use super::state::STATE;
use super::types::*;

/// Put X4's function back into every entry that still holds our hook; restored once none is left swapped.
pub fn entries_restore() {
    if !STATE.installed.is_set() {
        return;
    }
    for i in 0..ENTRIES {
        if STATE.swapped.get() & (1 << i) != 0 && entry_swap(i, c_api::hook_code(), x4_entry_value()) {
            STATE.swapped.set(STATE.swapped.get() & !(1 << i));
        }
    }
    if STATE.swapped.get() == 0 {
        STATE.installed.set(false);
        STATE.restored.set(true);
    }
}
