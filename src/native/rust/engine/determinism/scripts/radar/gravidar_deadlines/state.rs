//! What gravidar deadlines keeps. Arming and restore on the UI thread; `active` and the counters Interlocked; the
//! depth, the first-Move table and the tallies are the main thread's (Move runs there).
use x4::{AtomicI32, AtomicI64, CText, Cell, Flag};

use super::types::{TABLE, Tally};

/// The Interlocked counters of the status row (any thread).
pub struct Counts {
    /// Moves through the hook.
    pub calls: AtomicI64,
    /// Moves passed to X4 unscoped (not active, not admitted).
    pub passed: AtomicI64,
    /// Moves on another thread than the main one.
    pub threads: AtomicI64,
    /// Moves inside a scoped Move.
    pub nested: AtomicI64,
    /// Moves of sectors with a Gravidar field.
    pub fields: AtomicI64,
    /// First Moves of a sector.
    pub first: AtomicI64,
    /// First Moves whose deadline was set back to 0.
    pub rebased: AtomicI64,
    /// Moves whose factor pass was due.
    pub due: AtomicI64,
    /// Due Moves on a keyed word.
    pub keyed: AtomicI64,
    /// Due Moves of a sector without a portable key.
    pub unmapped: AtomicI64,
    /// Due Moves at full attention (X4's own 1 s deadline, no draw).
    pub native: AtomicI64,
    /// Low-attention passes that drew from the natural word.
    pub unscoped: AtomicI64,
    /// Passes that set a new deadline.
    pub passes: AtomicI64,
    /// Passes with a deadline 5 s or more ahead.
    pub low: AtomicI64,
    /// Passes with a nearer deadline.
    pub high: AtomicI64,
    /// Failures (each stops the gate).
    pub failures: AtomicI64,
}

/// The module's state.
#[repr(C, align(16))]
pub struct State {
    /// The hook scopes Moves: Interlocked.
    pub active: AtomicI32,
    /// Armed once (UI thread).
    pub armed: Flag,
    /// The Move slot holds our hook.
    pub installed: Flag,
    /// The slot was given back at the stop.
    pub restored: Flag,
    /// Scoped Moves open on the main thread.
    pub depth: Cell<i32>,
    /// The units' scan times were reset at admission.
    pub admitted: Flag,
    /// Runtime IDs of the sectors that have had their first Move (open addressing, 0 free).
    pub seen: Cell<[u64; TABLE]>,
    /// Sectors in `seen`.
    pub seen_count: Cell<u32>,
    /// This tick's tally.
    pub now: Cell<Tally>,
    /// The previous tick's tally.
    pub last: Cell<Tally>,
    /// Active units seen at admission.
    pub units_active: Cell<u64>,
    /// Active units whose scan times were reset.
    pub units_rebased: Cell<u64>,
    /// The counters.
    pub counts: Counts,
    /// Where arming or the last failure stopped (a static text).
    pub stage: Cell<CText>,
}

/// The module's state.
pub static STATE: State = State {
    active: AtomicI32::new(0),
    armed: Flag::new(false),
    installed: Flag::new(false),
    restored: Flag::new(false),
    depth: Cell::new(0),
    admitted: Flag::new(false),
    seen: Cell::new([0; TABLE]),
    seen_count: Cell::new(0),
    now: Cell::new(Tally::ZERO),
    last: Cell::new(Tally::ZERO),
    units_active: Cell::new(0),
    units_rebased: Cell::new(0),
    counts: Counts {
        calls: AtomicI64::new(0),
        passed: AtomicI64::new(0),
        threads: AtomicI64::new(0),
        nested: AtomicI64::new(0),
        fields: AtomicI64::new(0),
        first: AtomicI64::new(0),
        rebased: AtomicI64::new(0),
        due: AtomicI64::new(0),
        keyed: AtomicI64::new(0),
        unmapped: AtomicI64::new(0),
        native: AtomicI64::new(0),
        unscoped: AtomicI64::new(0),
        passes: AtomicI64::new(0),
        low: AtomicI64::new(0),
        high: AtomicI64::new(0),
        failures: AtomicI64::new(0),
    },
    stage: Cell::new(CText::of(c"idle")),
};

/// Set the stage text (C: gdl_stage = "...").
pub fn stage(text: &'static core::ffi::CStr) {
    STATE.stage.set(CText::of(text));
}

/// Change this tick's tally in place.
pub fn now_update(change: impl FnOnce(&mut Tally)) {
    let mut now = STATE.now.get();
    change(&mut now);
    STATE.now.set(now);
}
