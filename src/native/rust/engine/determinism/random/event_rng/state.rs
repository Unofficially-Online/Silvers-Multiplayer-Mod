//! What event RNG keeps. Counters are written by the delivering thread (the MoveWorker, or the loading thread at
//! boot); the atomics by any thread; arming, window and stop by the UI thread before or after the frames.
use x4::{AtomicI32, AtomicI64, CText, Cell, OwnCells};

use super::c_api::{self, WordSource};
use super::types::{Mode, RING, RowCells};

/// The module's state.
#[repr(C, align(16))]
pub struct State {
    /// 1 while armed (C's volatile LONG, set with InterlockedExchange).
    pub armed: AtomicI32,
    /// Keyed or observed (set at arming).
    pub mode: Cell<Mode>,
    /// The last step that refused or failed, for the status row.
    pub stage: Cell<CText>,
    /// Counters of the delivering thread (scope path and boot path).
    pub counts: Counts,
    /// Unthreaded failures, any thread (InterlockedIncrement64).
    pub foreign: AtomicI64,
    /// Any failure: a foreign thread, no word, an unwound scope (stops the gate).
    pub failures: AtomicI64,
    /// Scopes an exception unwound.
    pub unwound: AtomicI64,
    /// Open scopes now, delivering thread.
    pub depth: Cell<u32>,
    /// The deepest nesting seen.
    pub max_depth: Cell<u32>,
    /// First tick of the row window (0/0: rows of drawn deliveries only).
    pub window_from: Cell<u64>,
    /// Last tick of the row window.
    pub window_to: Cell<u64>,
    /// The row ring, allocated at the first arming.
    pub ring: Cell<Option<OwnCells<RowCells, RING>>>,
    /// Rows written so far (the next row's index).
    pub rows: AtomicI64,
    /// Where the delivering thread's word is (tests swap in their own).
    pub word_source: Cell<WordSource>,
}

/// The delivering thread's counters.
#[repr(C)]
pub struct Counts {
    /// Keyed-or-observed deliveries in admitted frames.
    pub calls: Cell<u64>,
    /// Of those, keyed.
    pub keyed: Cell<u64>,
    /// Of those, from a source without a portable key.
    pub local: Cell<u64>,
    /// Of those, with draws.
    pub drawn: Cell<u64>,
    /// Their draws.
    pub draws: Cell<u64>,
    /// Deliveries whose draws passed the cap.
    pub unknown: Cell<u64>,
    /// Deliveries before the frames (boot and loading).
    pub boot: Cell<u64>,
    /// Of those, keyed.
    pub boot_keyed: Cell<u64>,
    /// Trade-offer update deliveries.
    pub trade: Cell<u64>,
    /// Of those, with draws.
    pub trade_drawn: Cell<u64>,
    /// Their draws.
    pub trade_draws: Cell<u64>,
    /// Order-free sum of the deliveries' identities.
    pub keyset: Cell<u64>,
    /// Order-free sum of the identities with their draws.
    pub drawset: Cell<u64>,
    /// Deliveries whose source or event could not be read.
    pub unreadable: Cell<u64>,
}

/// The one state.
pub static STATE: State = State {
    armed: AtomicI32::new(0),
    mode: Cell::new(Mode::OFF),
    stage: Cell::new(CText::of(c"idle")),
    counts: Counts {
        calls: Cell::new(0),
        keyed: Cell::new(0),
        local: Cell::new(0),
        drawn: Cell::new(0),
        draws: Cell::new(0),
        unknown: Cell::new(0),
        boot: Cell::new(0),
        boot_keyed: Cell::new(0),
        trade: Cell::new(0),
        trade_drawn: Cell::new(0),
        trade_draws: Cell::new(0),
        keyset: Cell::new(0),
        drawset: Cell::new(0),
        unreadable: Cell::new(0),
    },
    foreign: AtomicI64::new(0),
    failures: AtomicI64::new(0),
    unwound: AtomicI64::new(0),
    depth: Cell::new(0),
    max_depth: Cell::new(0),
    window_from: Cell::new(0),
    window_to: Cell::new(0),
    ring: Cell::new(None),
    rows: AtomicI64::new(0),
    word_source: Cell::new(Some(c_api::thread_word)),
};
