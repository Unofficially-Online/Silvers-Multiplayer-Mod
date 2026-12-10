//! What the gate sweep keeps, in C's statics' types (the tests and the kept C part read and set them by their C
//! names). The records are under the lock, any thread; armed / installed / why are the UI thread's; the counters
//! interlocked.
use x4::sync::Lock;
use x4::{AtomicI32, AtomicI64, CText, Cell};

use super::types::{ENTRIES, Entry, Fns};

/// The module's state (C's gsw_* statics).
#[repr(C, align(16))]
pub struct State {
    /// The gate and ship pairs.
    pub entries: Cell<[Entry; ENTRIES]>,
    /// The records' lock (initialized at its first use).
    pub lock: Lock,
    /// 0 not initialized, 1 initializing, 2 ready (interlocked).
    pub lock_ready: AtomicI32,
    /// 1 once armed.
    pub armed: Cell<i32>,
    /// 1 while both gate entries are ours.
    pub installed: Cell<i32>,
    /// Why arming or the restore failed ("-" none).
    pub why: Cell<CText>,
    /// Why the tick check failed ("-" none).
    pub check_why: Cell<CText>,
    /// Gate updates swept.
    pub updates: AtomicI64,
    /// Crossings noted.
    pub crossings: AtomicI64,
    /// Crossings X4's own trigger took.
    pub taken: AtomicI64,
    /// Crossings handed to X4's trigger.
    pub fired: AtomicI64,
    /// Crossings dropped: the ship left, or the note was too old.
    pub left: AtomicI64,
    /// X4's functions, or a test's.
    pub fns: Fns,
}

/// The one state.
pub static STATE: State = State {
    entries: Cell::new([Entry::EMPTY; ENTRIES]),
    lock: Lock::new(),
    lock_ready: AtomicI32::new(0),
    armed: Cell::new(0),
    installed: Cell::new(0),
    why: Cell::new(CText::of(c"-")),
    check_why: Cell::new(CText::of(c"-")),
    updates: AtomicI64::new(0),
    crossings: AtomicI64::new(0),
    taken: AtomicI64::new(0),
    fired: AtomicI64::new(0),
    left: AtomicI64::new(0),
    fns: Fns {
        update: Cell::new(None),
        trigger: Cell::new(None),
        gtr: Cell::new(None),
        now: Cell::new(None),
        tick: Cell::new(None),
        is_class: Cell::new(None),
        disc: Cell::new(None),
    },
};

/// Set the arming's reason shown by the status row.
pub fn why(text: &'static core::ffi::CStr) {
    STATE.why.set(CText::of(text));
}
