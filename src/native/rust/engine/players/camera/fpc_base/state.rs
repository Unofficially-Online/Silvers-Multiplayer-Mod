//! What FPC base keeps. Arming, restore and the per-tick check on the frame thread; the copy hook runs on the
//! simulation thread and in presentation scopes; counters interlocked.
use x4::patch::CodePage;
use x4::{AtomicI64, CText, Cell, Flag};

use super::c_api::{CopyBase, SeatAnchor};
use super::types::{MODE_OFF, PAGE_BYTES, PATCH_BYTES};

/// The module's state.
#[repr(C, align(16))]
pub struct State {
    /// The entry's jump as written (frame thread at arming; the per-tick check compares it).
    pub patched: Cell<[u8; PATCH_BYTES]>,
    /// Our near page with the stub and the trampoline, None before the first arming (frame thread).
    pub page: Cell<Option<CodePage<PAGE_BYTES>>>,
    /// The entry's jump is ours (frame thread).
    pub installed: Flag,
    /// MODE_OFF, MODE_ON or MODE_OBSERVE (frame thread; the hook and the UI part read it).
    pub mode: Cell<i32>,
    /// The last refusal at arming, "-" none (frame thread; the status row).
    pub why: Cell<CText>,
    /// Copies X4 asked for (interlocked).
    pub calls: AtomicI64,
    /// Copies of the canonical player's controller (interlocked).
    pub p1: AtomicI64,
    /// The canonical player's base set to its seat (interlocked).
    pub seated: AtomicI64,
    /// X4's own copies run (interlocked).
    pub original: AtomicI64,
    /// Copies of a slot k's controller (interlocked).
    pub slots: AtomicI64,
    /// A slot's base set to its seat (interlocked).
    pub slot_seated: AtomicI64,
    /// ... from the seat's own target (an L or XL bridge) (interlocked).
    pub slot_target: AtomicI64,
    /// A slot's base kept as it was (interlocked).
    pub kept: AtomicI64,
    /// X4's seat anchor (set at arming; tests put theirs in).
    pub seat: Cell<Option<SeatAnchor>>,
    /// A C test's stand-in for X4's base copy, None: the trampoline (tests).
    pub original_test: Cell<Option<CopyBase>>,
}

/// The one state.
pub static STATE: State = State {
    patched: Cell::new([0; PATCH_BYTES]),
    page: Cell::new(None),
    installed: Flag::new(false),
    mode: Cell::new(MODE_OFF),
    why: Cell::new(CText::of(c"-")),
    calls: AtomicI64::new(0),
    p1: AtomicI64::new(0),
    seated: AtomicI64::new(0),
    original: AtomicI64::new(0),
    slots: AtomicI64::new(0),
    slot_seated: AtomicI64::new(0),
    slot_target: AtomicI64::new(0),
    kept: AtomicI64::new(0),
    seat: Cell::new(None),
    original_test: Cell::new(None),
};
