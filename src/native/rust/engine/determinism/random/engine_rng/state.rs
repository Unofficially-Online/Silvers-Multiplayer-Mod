//! What engine RNG keeps: arming, check and stop on the UI thread; the draw's counters are plain (C's `++`), the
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
    /// Draws keyed by the ship's portable key.
    pub keyed: Cell<u64>,
    /// Draws outside admitted frames and the load (X4's word kept).
    pub native: Cell<u64>,
    /// Draws left to X4's word: no key and a class outside the image.
    pub unmapped: Cell<u64>,
    /// Draws without a portable key, keyed by the ship's class.
    pub fallback: Cell<u64>,
    /// Draws of the snapshot load (stream 2).
    pub load: Cell<u64>,
    /// Calls through the controller attach site, including unkeyed calls.
    pub attach_keyed: Cell<u64>,
    /// The optional site is active.
    pub attach_installed: Cell<i32>,
    /// The optional swap still needs restoring.
    pub attach_done: Cell<i32>,
    /// The stage reached by the optional swap.
    pub attach_stage: Cell<CText>,
    /// Failed gate-tick checks (stop 136).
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
    native: Cell::new(0),
    unmapped: Cell::new(0),
    fallback: Cell::new(0),
    load: Cell::new(0),
    attach_keyed: Cell::new(0),
    attach_installed: Cell::new(0),
    attach_done: Cell::new(0),
    attach_stage: Cell::new(CText::of(c"off")),
    failures: AtomicI64::new(0),
    stage: Cell::new(CText::of(c"idle")),
};

/// C's `++counter` of a plain counter.
pub fn bump(counter: &Cell<u64>) {
    counter.set(counter.get().wrapping_add(1));
}
