//! The stop: Jolt's entry back to X4's. The batches keep the layout (X4 deals into whatever there is) (C:
//! wlay_restore).
use x4::{CText, Ordering};

use super::c_api;
use super::state::STATE;
use super::workers_arm::{jolt_native, swap_jolt};

/// Nothing pending; the entry back (else the stage "restore_foreign"); disarmed when the entry is X4's.
pub fn restore() {
    STATE.pending.swap(0, Ordering::SeqCst);
    if STATE.jolt.is_set() {
        if swap_jolt(c_api::jolt_code(), jolt_native()) {
            STATE.jolt.set(false);
        } else {
            STATE.stage.set(CText::of(c"restore_foreign"));
        }
    }
    if STATE.armed.is_set() && !STATE.jolt.is_set() {
        STATE.armed.set(false);
        STATE.restored.set(true);
    }
}
