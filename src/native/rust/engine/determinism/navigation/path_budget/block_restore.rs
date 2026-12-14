//! At the stop: X4's block back, only while the block still holds ours (C: pbud_restore).
use x4::{CText, Ordering};

use super::block_verify::owned;
use super::block_write::switch;
use super::c_api;
use super::state::STATE;

/// X4's block back; a block someone else changed is left as it is.
pub fn restore() {
    if !c_api::installed() {
        return;
    }
    if !owned() {
        STATE.stage.set(CText::of(c"restore_foreign"));
        return;
    }
    if !switch(&STATE.ours.get(), &STATE.original.get()) {
        STATE.stage.set(CText::of(c"stuck"));
        STATE.failures.fetch_add(1, Ordering::SeqCst);
        return;
    }
    STATE.any.store(0, Ordering::SeqCst);
    c_api::set_installed(false);
    STATE.restored.set(true);
    STATE.stage.set(CText::of(c"restored"));
}
