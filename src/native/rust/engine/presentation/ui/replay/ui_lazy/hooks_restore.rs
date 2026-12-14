//! X4's bytes back at the stop (ul_restore); a target no longer ours stays as it is.
use super::c_api;
use super::state::STATE;
use super::types::{MODE_OFF, TARGETS};

/// Gives each target we patched its bytes back; off once none is left.
pub fn restore() {
    if STATE.installed.get() == 0 {
        return;
    }
    for i in 0..TARGETS as u32 {
        if (STATE.done.get() >> i) & 1 == 0 || c_api::target_state(i) != 1 {
            continue;
        }
        if restore_target(i) {
            STATE.done.set(STATE.done.get() & !(1 << i));
        }
    }
    if STATE.done.get() == 0 {
        STATE.installed.set(0);
        STATE.restored.set(1);
        STATE.mode.set(MODE_OFF);
    }
}

/// X4's stolen bytes back at target `i` in place of our jump; false when its bytes changed under us.
fn restore_target(i: u32) -> bool {
    let now = c_api::read_target_bytes(i);
    let orig = c_api::stolen_bytes(i);
    c_api::swap_target(i, &now, &orig)
}
