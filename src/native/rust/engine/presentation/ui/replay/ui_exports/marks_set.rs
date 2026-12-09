//! The marks on hooked exports, by name, after the arming (gate.ui_exports_block, gate.ui_exports_relay_kinds):
//! 'block' refuses a marked export; a relay kind string makes 'block' capture the call for the relay instead.
use core::ffi::c_char;

use super::names_find::find;
use super::state::STATE;
use super::types::{KINDS, RELAY_KINDS};

/// Marks the hooked export `name` for 'block'; false when it is not hooked (ux_mark_block).
pub fn set_block(name: &[u8]) -> bool {
    let Some(i) = find(name) else {
        return false;
    };
    STATE.block.set_at(i as usize, 1);
    true
}

/// Gives the hooked export `name` its relay kind string; false when it is not hooked, the string is longer than
/// KINDS or holds a byte that is no kind (ux_mark_relay; C's strspn over "Uqibfds" stops at a NUL too).
pub fn set_relay(name: &[u8], kinds: &[u8]) -> bool {
    let Some(i) = find(name) else {
        return false;
    };
    if kinds.len() > KINDS || !kinds.iter().all(|c| RELAY_KINDS.contains(c)) {
        return false;
    }
    for (j, &c) in kinds.iter().enumerate() {
        STATE.kinds.set_at2(i as usize, j, c as c_char);
    }
    STATE.kinds.set_at2(i as usize, kinds.len(), 0);
    true
}
