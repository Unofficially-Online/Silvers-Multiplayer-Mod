//! What pilot room attention keeps in Rust: the counters (Interlocked: X4 computes attention on any thread) and
//! the tests' stand-ins for X4's compute and SetAttention. The kept C part owns prat_on, prat_installed,
//! prat_why and prat_failed_rva.
use x4::{AtomicI64, Cell};

use super::c_api::{ComputeFn, SetFn};

/// The module's state.
#[repr(C, align(16))]
pub struct State {
    /// Tests: in place of X4's compute.
    pub compute_override: Cell<Option<ComputeFn>>,
    /// Tests: in place of X4's SetAttention.
    pub set_override: Cell<Option<SetFn>>,
    /// Rooms whose attention X4 asked through the hook.
    pub asked: AtomicI64,
    /// Answers raised to inroom.
    pub raised: AtomicI64,
    /// Rooms the pass had X4 recompute.
    pub recomputed: AtomicI64,
}

/// The one state of the module.
pub static STATE: State = State {
    compute_override: Cell::new(None),
    set_override: Cell::new(None),
    asked: AtomicI64::new(0),
    raised: AtomicI64::new(0),
    recomputed: AtomicI64::new(0),
};

/// prat_reset: the counters from 0.
pub fn reset() {
    STATE.asked.store(0, x4::Ordering::SeqCst);
    STATE.raised.store(0, x4::Ordering::SeqCst);
    STATE.recomputed.store(0, x4::Ordering::SeqCst);
}
