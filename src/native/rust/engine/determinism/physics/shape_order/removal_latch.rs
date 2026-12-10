//! The apply's removal of a stand-in and its append of the real child: the removal is latched, the append that
//! follows it moves the new child back to the stand-in's index (C: sorder_remove_with, sorder_add_with).
use x4::Address;

use super::child_write::move_child;
use super::state::STATE;
use super::types::Removal;
use super::{fail, ready};

/// After X4's RemoveShape (`original` already called by the caller first): latch the removal when ready.
pub fn latch_removal(compound: Address, index: u32) {
    if !ready() {
        STATE.counts.native.bump();
        return;
    }
    if STATE.current.get().pending != 0 {
        fail(c"removal_unpaired");
    }
    STATE.current.set(Removal { compound, index, pending: 1 });
    STATE.counts.removals.bump();
}

/// After X4's AddShape: a latched removal of the same compound moves the appended child back to its index.
pub fn apply_append(compound: Address, bounds: impl FnOnce(u32, u32)) {
    if !ready() {
        STATE.counts.native.bump();
        set_pending(0);
        return;
    }
    let current = STATE.current.get();
    if current.pending == 0 {
        STATE.counts.appends.bump(); // a new child, no stand-in removed: native append
        return;
    }
    set_pending(0);
    if current.compound != compound {
        fail(c"compound_mismatch");
        return;
    }
    move_child(compound, current.index, bounds);
}

/// The latched removal's pending flag alone (C's `sorder_cur.pending = v`).
fn set_pending(pending: i32) {
    let mut current = STATE.current.get();
    current.pending = pending;
    STATE.current.set(current);
}
