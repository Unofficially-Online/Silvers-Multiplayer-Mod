//! The rows (a ring) and the failures that stop the gate.
use core::ffi::CStr;

use x4::{CText, Ordering, gate};

use super::state::STATE;
use super::types::{RING, RowKind};

/// A failure: the stage's text, and one more failure (C's ma_fail).
pub fn fail(why: &'static CStr) {
    STATE.stage.set(CText::of(why));
    STATE.failures.fetch_add(1, Ordering::SeqCst);
}

/// One row; `ready` is -1 while it is written and the row's index once it is; nothing without a ring (C's
/// ma_note).
pub fn note(kind: RowKind, id: u64, slot: u32, other: u64) {
    let Some(ring) = STATE.ring.get() else {
        return;
    };
    let index = STATE.rows.fetch_add(1, Ordering::SeqCst);
    let row = &ring.rows()[(index as u64 % RING as u64) as usize];
    row.ready.swap(-1, Ordering::SeqCst);
    row.tick.set(gate::tick());
    row.id.set(id);
    row.other.set(other);
    row.slot.set(slot);
    row.kind.set(kind as u8);
    row.ready.swap(index, Ordering::SeqCst);
}
