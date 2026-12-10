//! What Script RNG MD checks keep. The arm and the restore run on the UI thread before the load and at the stop;
//! the checks on any thread X4 runs them on (counters interlocked). The patch's 16-byte blocks stay in the kept C
//! part (c_kept.h). C-named fields are test-visible.
use x4::{AtomicI64, Cell};

use super::types::SITES;

/// The arm's state and the counters (C's script_rng_md.h statics).
#[repr(C, align(16))]
pub struct State {
    /// 1 once the three calls are ours (written by the arm).
    pub armed: Cell<i32>,
    /// 1 when the restore gave every installed call back.
    pub restored: Cell<i32>,
    /// 1 per call while it is aimed at the thunk.
    pub installed: Cell<[i32; SITES]>,
    /// Checks through each call (interlocked).
    pub calls: [AtomicI64; SITES],
    /// Checks from a return address that is none of the calls (interlocked).
    pub foreign: AtomicI64,
    /// Failures, stop 86 (interlocked; the boot hold reads it too).
    pub failures: AtomicI64,
}

/// The one State.
pub static STATE: State = State {
    armed: Cell::new(0),
    restored: Cell::new(0),
    installed: Cell::new([0; SITES]),
    calls: [const { AtomicI64::new(0) }; SITES],
    foreign: AtomicI64::new(0),
    failures: AtomicI64::new(0),
};
