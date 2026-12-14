//! What path budget keeps. Armed and restored on the UI thread, checked on the gate thread; `any`, `original` and
//! `ours` are read by the gate's patch view on any thread; the tests set the counters and the stage. The armed N
//! and the installed flag stay C's (path_budget/c_shared.h: path_parallel reads them by name): c_api.rs.
use x4::{AtomicI32, AtomicI64, CText, Cell, Flag};

use super::types::SIZE;

/// Path budget's state (C's pbud_* variables).
#[repr(C, align(16))]
pub struct State {
    /// X4's clock block as it was at arming (UI thread).
    pub original: Cell<[u8; SIZE]>,
    /// Our block for the armed N (UI thread at arming).
    pub ours: Cell<[u8; SIZE]>,
    /// Switch tries that found a thread inside the block.
    pub busy: Cell<u32>,
    /// The last restore put X4's block back.
    pub restored: Flag,
    /// The block may hold our bytes: the gate's patch view is on (Interlocked).
    pub any: AtomicI32,
    /// Failures; the tick check stops the gate on any (Interlocked).
    pub failures: AtomicI64,
    /// What happened last: a stage or the failure's name.
    pub stage: Cell<CText>,
}

/// The one state.
pub static STATE: State = State {
    original: Cell::new([0; SIZE]),
    ours: Cell::new([0; SIZE]),
    busy: Cell::new(0),
    restored: Flag::new(false),
    any: AtomicI32::new(0),
    failures: AtomicI64::new(0),
    stage: Cell::new(CText::of(c"idle")),
};
