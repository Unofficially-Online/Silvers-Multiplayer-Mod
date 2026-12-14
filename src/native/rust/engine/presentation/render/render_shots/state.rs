//! Private move-worker state. The samples, notes, swap stack and test-visible counters remain C-owned.
use x4::Cell;

use super::types::HASH;

/// Elapsed microseconds for a sample or a full apply and restore.
pub struct Timing {
    /// The current or most recently completed measurement.
    pub last: Cell<u64>,
    /// Sum over completed calls.
    pub sum: Cell<u64>,
    /// Largest completed measurement.
    pub max: Cell<u64>,
}

impl Timing {
    /// Start all three measurements at zero.
    const fn new() -> Self {
        Self { last: Cell::new(0), sum: Cell::new(0), max: Cell::new(0) }
    }

    /// Accumulate only a completed sample or frame.
    pub fn finish(&self) {
        self.sum.set(self.sum.get().wrapping_add(self.last.get()));
        if self.last.get() > self.max.get() {
            self.max.set(self.last.get());
        }
    }
}

/// The move worker alternates the pointer indexes and publishes measurements to status.
#[repr(C, align(16))]
pub struct State {
    /// One open-addressed index per sample generation.
    pub hash: [Cell<[u32; HASH]>; 2],
    /// Step sampling times.
    pub sample: Timing,
    /// Draw and restore times.
    pub apply: Timing,
    /// Searches for a nearby drawn endpoint.
    pub aims: Cell<u64>,
    /// Searches that found one.
    pub aimed: Cell<u64>,
    /// Draws corrected for a predicted source.
    pub ahead_from: Cell<u64>,
    /// Draws corrected for a predicted destination.
    pub ahead_to: Cell<u64>,
    /// Ended samples close to the drawn ship.
    pub hits: Cell<u64>,
    /// Total remaining display error in metres.
    pub hit_sum: Cell<f64>,
    /// Largest remaining error.
    pub hit_max: Cell<f64>,
    /// Sum of the corresponding prediction leads.
    pub hit_lead: Cell<f64>,
}

/// The original zero-initialised static storage.
pub static STATE: State = State {
    hash: [const { Cell::new([0; HASH]) }; 2],
    sample: Timing::new(),
    apply: Timing::new(),
    aims: Cell::new(0),
    aimed: Cell::new(0),
    ahead_from: Cell::new(0),
    ahead_to: Cell::new(0),
    hits: Cell::new(0),
    hit_sum: Cell::new(0.0),
    hit_max: Cell::new(0.0),
    hit_lead: Cell::new(0.0),
};
