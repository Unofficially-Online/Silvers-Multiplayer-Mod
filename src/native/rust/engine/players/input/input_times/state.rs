//! What input times keep. Marks come from the main and UI threads, unsynchronised, as in C; the row's reader is
//! the UI thread.
use x4::Cell;

use super::types::{BINS, Marks, RING, SPANS};

/// The module's state.
#[repr(C, align(16))]
pub struct State {
    /// Marks per capture tick, by tick modulo the ring.
    pub rows: [Marks; RING],
    /// The histograms: `SPANS` rows of `BINS` counts (C's `[SPANS][BINS]`).
    pub bins: Cell<[[u16; BINS]; SPANS]>,
    /// Samples in each histogram.
    pub counts: Cell<[u32; SPANS]>,
    /// The counter value at the start of the current step.
    pub start_at: Cell<i64>,
    /// Counter ticks per second; 0 until first needed.
    pub frequency: Cell<i64>,
    /// A fixed clock reading for tests; 0 = use the counter.
    pub now_override: Cell<i64>,
}

/// The one state.
pub static STATE: State = State {
    rows: [const { Marks::new() }; RING],
    bins: Cell::new([[0; BINS]; SPANS]),
    counts: Cell::new([0; SPANS]),
    start_at: Cell::new(0),
    frequency: Cell::new(0),
    now_override: Cell::new(0),
};
