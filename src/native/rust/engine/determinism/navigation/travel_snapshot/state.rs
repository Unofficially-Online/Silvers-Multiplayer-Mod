//! MoveWorker's private cache and latest receipt, plus the static scratch for unpatched hash checks.
//! The gate, admission, path determinism and the tests share the remaining state through c_shared.h.
use x4::Cell;

use super::types::{CAPACITY, Member};

/// Largest byte window a caller can verify through the original-byte view.
pub const PIN_BYTES: usize = 16384;

/// The current and largest duration of a step, both published by MoveWorker.
pub struct Timing {
    /// Latest duration in microseconds.
    pub last: Cell<u64>,
    /// Largest completed duration in microseconds.
    pub peak: Cell<u64>,
}

impl Timing {
    /// No observations yet.
    const fn new() -> Self {
        Self { last: Cell::new(0), peak: Cell::new(0) }
    }

    /// Publish the last value first and raise the high-water mark only if necessary.
    pub fn record(&self, micros: u64) {
        self.last.set(micros);
        if micros > self.peak.get() {
            self.peak.set(micros);
        }
    }
}

/// Travel snapshot's private storage.
#[repr(C, align(16))]
pub struct State {
    /// Members at their positions in MoveWorker's last walk.
    pub sequence: Cell<[Member; CAPACITY]>,
    /// The pin caller's copy of the image before the leader read moved.
    pub original: Cell<[u8; PIN_BYTES]>,
    /// Total agents in the last complete walk.
    pub agents: Cell<u64>,
    /// Agents with a nonzero travel flag in that walk.
    pub flagged: Cell<u64>,
    /// Agents from the unassigned list.
    pub fresh: Cell<u64>,
    /// Portable sum for the last complete walk.
    pub hash: Cell<u64>,
    /// Agents without a key.
    pub unmapped: Cell<u64>,
    /// Nonzero flags without a key.
    pub unmapped_flagged: Cell<u64>,
    /// Agents keyed by created ID.
    pub created: Cell<u64>,
    /// MoveWorker's job baseline at release, then the difference at join.
    pub jobs: Cell<u64>,
    /// Performance counter at release.
    pub release_qpc: Cell<i64>,
    /// Snapshot time.
    pub snapshot: Timing,
    /// Time from release to the serial join.
    pub pass: Timing,
    /// Time spent draining jobs after join.
    pub wait: Timing,
}

/// One state for all passes.
pub static STATE: State = State {
    sequence: Cell::new([Member::EMPTY; CAPACITY]),
    original: Cell::new([0; PIN_BYTES]),
    agents: Cell::new(0),
    flagged: Cell::new(0),
    fresh: Cell::new(0),
    hash: Cell::new(0),
    unmapped: Cell::new(0),
    unmapped_flagged: Cell::new(0),
    created: Cell::new(0),
    jobs: Cell::new(0),
    release_qpc: Cell::new(0),
    snapshot: Timing::new(),
    pass: Timing::new(),
    wait: Timing::new(),
};
