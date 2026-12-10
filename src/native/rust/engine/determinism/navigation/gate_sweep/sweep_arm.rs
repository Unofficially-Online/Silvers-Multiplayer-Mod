//! gate.gate_sweep(): before the snapshot load and the first admitted frame, on the UI thread. The pins and the
//! two vtable swaps are the kept C part (c_kept_fns.h, c_kept.h), reached through c_api imports.
use x4::{gate, os};

use super::c_api;
use super::state::{STATE, why};

/// The arm may run: a session, a snapshot load not yet started, no frame admitted, the UI thread.
fn arm_time() -> bool {
    gate::active()
        && gate::boot_mode() != 0
        && gate::boot_phase() == 0
        && gate::tick() == 0
        && os::thread_id() == gate::frame_thread()
}

/// Pins, then both entries ours; true when armed (the repeat: true while a session runs).
pub fn arm() -> bool {
    if STATE.installed.get() != 0 {
        return gate::active();
    }
    if !arm_time() {
        why(c"late");
        return false;
    }
    if c_api::pins() == 0 {
        why(c"pins");
        return false;
    }
    if c_api::install() == 0 {
        return false;
    }
    STATE.armed.set(1);
    true
}
