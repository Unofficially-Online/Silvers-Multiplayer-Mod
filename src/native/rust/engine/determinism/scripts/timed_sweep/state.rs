//! What timed sweep keeps. Arming on the frame thread (kept C); the counters and the hash Interlocked, from any
//! thread X4 sweeps on. The ring of rows, its lock, the page and the patched bytes are C (c_shared_*.h).
use x4::{AtomicI64, CText, Cell, Flag};

use super::types::{BY_COUNT, MODE_OFF, ScopeFn, SweepFn};

/// The module's state.
#[repr(C, align(16))]
pub struct State {
    /// MODE_OFF, MODE_ON or MODE_OBSERVE (written by the kept C arming).
    pub mode: Cell<i32>,
    /// The entry jump is in place (kept C arming).
    pub installed: Flag,
    /// Why arming stopped, "-" when armed (a static text).
    pub why: Cell<CText>,
    /// Due sweeps made at a simulation read: Interlocked.
    pub sim: AtomicI64,
    /// Due sweeps in a client's own scope: Interlocked.
    pub local: AtomicI64,
    /// Sweeps not due: Interlocked.
    pub passed: AtomicI64,
    /// Due sweeps per client scope: Interlocked.
    pub by: [AtomicI64; BY_COUNT],
    /// Rows written (the ring keeps the last ROWS): Interlocked.
    pub rows: AtomicI64,
    /// The order-free sum of the simulation's sweeps: Interlocked.
    pub hash: AtomicI64,
    /// Tests only: X4's sweep in place of the trampoline.
    pub original_test: Cell<Option<SweepFn>>,
    /// Tests only: the caller's scope.
    pub scope_test: Cell<Option<ScopeFn>>,
}

/// The module's state.
pub static STATE: State = State {
    mode: Cell::new(MODE_OFF),
    installed: Flag::new(false),
    why: Cell::new(CText::of(c"off")),
    sim: AtomicI64::new(0),
    local: AtomicI64::new(0),
    passed: AtomicI64::new(0),
    by: [const { AtomicI64::new(0) }; BY_COUNT],
    rows: AtomicI64::new(0),
    hash: AtomicI64::new(0),
    original_test: Cell::new(None),
    scope_test: Cell::new(None),
};
