//! What build RNG keeps: arming, check and stop on the UI thread; the draw's counters are plain (C's `++`), the
//! failure count atomic.
use x4::{Address, AtomicI64, CText, Cell};

/// The module's state.
#[repr(C, align(16))]
pub struct State {
    /// 1 from the arming until the stop put X4's call back.
    pub installed: Cell<i32>,
    /// 1 once the stop put X4's call back.
    pub restored: Cell<i32>,
    /// 1 while the site's displacement is ours.
    pub done: Cell<i32>,
    /// The near page with the trampoline (kept C allocates and writes it).
    pub page: Cell<Address>,
    /// Draws keyed by the storage's portable key.
    pub keyed: Cell<u64>,
    /// Draws outside admitted frames (the snapshot load).
    pub loading: Cell<u64>,
    /// Never counted (always 0; the row keeps it).
    pub native: Cell<u64>,
    /// Draws left to X4's word: no word, no game time or a class outside the image.
    pub unmapped: Cell<u64>,
    /// Draws without a portable key, keyed by the storage's class.
    pub fallback: Cell<u64>,
    /// Failed gate-tick checks (stop 152).
    pub failures: AtomicI64,
    /// Where the arming or the check stands.
    pub stage: Cell<CText>,
}

/// The one state.
pub static STATE: State = State {
    installed: Cell::new(0),
    restored: Cell::new(0),
    done: Cell::new(0),
    page: Cell::new(Address::NULL),
    keyed: Cell::new(0),
    loading: Cell::new(0),
    native: Cell::new(0),
    unmapped: Cell::new(0),
    fallback: Cell::new(0),
    failures: AtomicI64::new(0),
    stage: Cell::new(CText::of(c"idle")),
};

/// C's `++counter` of a plain counter.
pub fn bump(counter: &Cell<u64>) {
    counter.set(counter.get().wrapping_add(1));
}
