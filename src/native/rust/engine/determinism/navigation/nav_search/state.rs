//! What the nav search keeps, in C's statics' types (the tests and the kept C part read and set them by their C
//! names). Arm and restore run on the UI thread; the counter reads and the watch on any thread that searches
//! (their counters interlocked); the rows' buffer under its lock. The per-thread record is the c_vars entry navs_t.
use x4::crt::CBlock;
use x4::sync::SrwLock;
use x4::{AtomicI32, AtomicI64, CText, Cell};

use super::types::{Mode, RATE, SinkFn};

/// The module's state (C's navs_* statics apart from the kept C part's page and tables).
#[repr(C, align(16))]
pub struct State {
    /// 1 while the two counter sites call our slots.
    pub installed: Cell<i32>,
    /// 1 once the stop gave X4's sites back.
    pub restored: Cell<i32>,
    /// 1 while the search's entry jumps to the watch.
    pub wrapped: Cell<i32>,
    /// Mode::OFF / OBSERVE / STEPS (written by the UI thread, read by every searching thread).
    pub mode: Cell<i32>,
    /// 1 from the arm's switch to the restore: the original-byte view hides our sites (interlocked).
    pub any: AtomicI32,
    /// Steps a second of limit.
    pub rate: Cell<u64>,
    /// The watch's first tick (0: no watch).
    pub from: Cell<u64>,
    /// The watch's last tick (0: no watch).
    pub to: Cell<u64>,
    /// The stage of arming, checking and restoring, for the status row.
    pub stage: Cell<CText>,
    /// Loop runs started.
    pub searches: AtomicI64,
    /// Nodes of the closed runs.
    pub steps: AtomicI64,
    /// Runs stopped by the budget.
    pub stops: AtomicI64,
    /// Runs X4's clock gave up ('observe').
    pub timeouts: AtomicI64,
    /// The largest run.
    pub max_steps: AtomicI64,
    /// The largest run that ended by itself.
    pub max_free: AtomicI64,
    /// NAV_SEARCH rows kept.
    pub rows: AtomicI64,
    /// NAV_SEARCH rows lost (no room).
    pub dropped: AtomicI64,
    /// Changed sites seen by the tick check.
    pub failures: AtomicI64,
    /// Search calls the watch saw.
    pub calls_seen: AtomicI64,
    /// Where the rows go at a flush (set by gate.nav_search_watch).
    pub sink: Cell<Option<SinkFn>>,
    /// The rows' buffer's lock.
    pub lock: SrwLock,
    /// The rows' buffer (C heap).
    pub buffer: Cell<Option<CBlock<x4::c::c_char>>>,
    /// Bytes of rows in the buffer.
    pub used: Cell<usize>,
    /// The buffer's size as asked of the heap.
    pub capacity: Cell<usize>,
    /// X4's seconds per counter tick, read at the arm (tests: their own).
    pub tick_seconds: Cell<f64>,
    /// The counter's ticks a second, read at the arm.
    pub qpc_hz: Cell<i64>,
}

/// The one state.
pub static STATE: State = State {
    installed: Cell::new(0),
    restored: Cell::new(0),
    wrapped: Cell::new(0),
    mode: Cell::new(Mode::OFF.value()),
    any: AtomicI32::new(0),
    rate: Cell::new(RATE),
    from: Cell::new(0),
    to: Cell::new(0),
    stage: Cell::new(CText::of(c"idle")),
    searches: AtomicI64::new(0),
    steps: AtomicI64::new(0),
    stops: AtomicI64::new(0),
    timeouts: AtomicI64::new(0),
    max_steps: AtomicI64::new(0),
    max_free: AtomicI64::new(0),
    rows: AtomicI64::new(0),
    dropped: AtomicI64::new(0),
    failures: AtomicI64::new(0),
    calls_seen: AtomicI64::new(0),
    sink: Cell::new(None),
    lock: SrwLock::new(),
    buffer: Cell::new(None),
    used: Cell::new(0),
    capacity: Cell::new(0),
    tick_seconds: Cell::new(0.0),
    qpc_hz: Cell::new(0),
};

/// The mode as a Mode.
pub fn mode() -> Mode {
    match STATE.mode.get() {
        2 => Mode::STEPS,
        1 => Mode::OBSERVE,
        _ => Mode::OFF,
    }
}

/// Set the stage shown by the status row.
pub fn stage(text: &'static core::ffi::CStr) {
    STATE.stage.set(CText::of(text));
}
