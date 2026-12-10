//! What economy load keeps: arming, check and restore on the UI and gate threads; the loading thread's counts are
//! atomic (C's Interlocked), the draws and the two sums plain.
use x4::{Address, AtomicI64, CText, Cell};

use super::types::{ScheduleFn, WordFn};

/// The module's state.
#[repr(C, align(16))]
pub struct State {
    /// 1 from the arming until the stop put X4's call back.
    pub installed: Cell<i32>,
    /// 1 once the stop put X4's call back.
    pub restored: Cell<i32>,
    /// The near page with the stub (kept C allocates and writes it).
    pub page: Cell<Address>,
    /// Keyed calls entered (every call through the stub).
    pub calls: AtomicI64,
    /// Calls keyed and scheduled.
    pub keyed: AtomicI64,
    /// Containers without a saved ID, keyed by their import order.
    pub unmapped: AtomicI64,
    /// Calls off the UI thread.
    pub threads: AtomicI64,
    /// Failures (stop 177).
    pub failures: AtomicI64,
    /// Draws made on the keyed words.
    pub draws: Cell<u64>,
    /// The order-free sum of the keys.
    pub keyset: Cell<u64>,
    /// The order-free sum of each saved ID with its next run.
    pub nextset: Cell<u64>,
    /// Where the arming, a call or the check stands.
    pub stage: Cell<CText>,
    /// A test's schedule instead of X4's.
    pub native: Cell<Option<ScheduleFn>>,
    /// A test's thread word instead of X4's.
    pub word_fn: Cell<Option<WordFn>>,
}

/// The one state.
pub static STATE: State = State {
    installed: Cell::new(0),
    restored: Cell::new(0),
    page: Cell::new(Address::NULL),
    calls: AtomicI64::new(0),
    keyed: AtomicI64::new(0),
    unmapped: AtomicI64::new(0),
    threads: AtomicI64::new(0),
    failures: AtomicI64::new(0),
    draws: Cell::new(0),
    keyset: Cell::new(0),
    nextset: Cell::new(0),
    stage: Cell::new(CText::of(c"idle")),
    native: Cell::new(None),
    word_fn: Cell::new(None),
};
