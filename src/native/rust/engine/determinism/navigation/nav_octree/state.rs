//! The join's private sort buffer and snapshot queue. Request tables and counters remain in C.
use x4::Cell;

use super::types::{Candidate, DUE_MAX, Fresh, NOCT_FRESH, PIN_BYTES};

/// Scratch used by the main thread under the octree lock.
#[repr(C, align(16))]
pub struct State {
    /// Static copy used for whole-function checks on the original bytes.
    pub pin: Cell<[u8; PIN_BYTES]>,
    /// Main-thread candidates in table order for a deadline join.
    pub due: Cell<[Candidate; DUE_MAX]>,
    /// Main-thread candidates in assignment order for replay.
    pub replay: Cell<[Candidate; DUE_MAX]>,
    /// Keys removed from the shared queue before the join calls the collector.
    pub snapshot_keys: Cell<[u64; NOCT_FRESH]>,
    /// Unique portable requests collected at the join.
    pub fresh: Cell<[Fresh; NOCT_FRESH]>,
}

/// One static list across joins.
pub static STATE: State = State {
    pin: Cell::new([0; PIN_BYTES]),
    due: Cell::new([Candidate { key: 0, generation: 0 }; DUE_MAX]),
    replay: Cell::new([Candidate { key: 0, generation: 0 }; DUE_MAX]),
    snapshot_keys: Cell::new([0; NOCT_FRESH]),
    fresh: Cell::new([Fresh { key: 0, portable: 0, generation: 0, class: 0 }; NOCT_FRESH]),
};
