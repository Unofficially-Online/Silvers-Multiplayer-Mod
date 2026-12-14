//! At the stop and on an abort, before X4 runs on (C's uirh_uninstall): X4's own bytes again; the flag is X4's to
//! act on.
use super::branch_swap::swap;
use super::state::STATE;
use super::types::{ORIGINAL, PATCHED};

/// X4's word back when the jump is ours; whether the jump is out (a site somebody changed keeps the mark: false).
pub fn uninstall() -> bool {
    if STATE.patched.get() != 0 && swap(PATCHED, ORIGINAL) {
        STATE.patched.set(0);
    }
    STATE.patched.get() == 0
}
