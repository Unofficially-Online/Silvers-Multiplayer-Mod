//! At the gate's stop (C's park_restore): X4's byte back, and the client draws every frame again. A byte somebody
//! else changed stays.
use x4::{CText, Ordering};

use super::branch_set::swap;
use super::state::STATE;
use super::types::{JE, JMP};

/// X4's je back when ours; false when the byte was no longer ours (stage "restore_failed"). Disarms.
pub fn restore() -> bool {
    let mut ok = true;
    if STATE.patched.load(Ordering::SeqCst) != 0 {
        if swap(JMP, JE) {
            STATE.patched.swap(0, Ordering::SeqCst);
        } else {
            ok = false;
            STATE.stage.set(CText::of(c"restore_failed"));
        }
    }
    if ok && STATE.armed.get() != 0 {
        let failed = STATE.failures.load(Ordering::SeqCst) != 0;
        STATE.stage.set(CText::of(if failed { c"failed" } else { c"restored" }));
    }
    STATE.armed.set(0);
    ok
}
