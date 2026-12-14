//! What pilot travel keeps in Rust. The rules run where X4 calls its travel routines (the simulation step, the
//! UI thread); the cruise answers in X4's pathing pass; counters Interlocked; the rows ring is written field by
//! field without a lock (a status aid). The kept C part owns the sites, the page and the arming state.
use x4::{AtomicI64, Cell};

use super::c_api::{
    CruiseTestFn, EnterTestFn, LeaveTestFn, PostTestFn, ResumeTestFn, ShipTestFn, TargetTestFn, TellTestFn,
};
use super::types::ROWS;

/// The module's counters (C's volatile LONG64 ptrv_* counts).
#[repr(C)]
pub struct Counts {
    /// Calls per kind (start, stop, disrupt, post).
    pub calls: [AtomicI64; 4],
    /// Calls for a slot 2..N's ship per kind.
    pub slot_calls: [AtomicI64; 3],
    /// Calls run in the slot's scope per kind.
    pub scoped: [AtomicI64; 3],
    /// Calls inside the slot's own input replay (its scope already open).
    pub inside: AtomicI64,
    /// Calls while another slot's scope was open.
    pub busy: AtomicI64,
    /// Calls whose scope could not open.
    pub refused: AtomicI64,
    /// Drives stopped after a disrupt with no travel activity.
    pub stops: AtomicI64,
    /// Posts forwarded to slot k.
    pub told: AtomicI64,
    /// Travel starts resumed after the deferred adapter.
    pub resumed: AtomicI64,
    /// Rows written (the ring's next index).
    pub row_count: AtomicI64,
    /// Cruise answers asked.
    pub cruise_calls: AtomicI64,
    /// Cruise answers given for a slot's ship.
    pub cruise_slots: AtomicI64,
}

/// One row of the status ring: tick, site, slot, activity before and after, mode.
#[repr(C)]
pub struct NoteRow {
    /// The gate tick.
    pub tick: Cell<u64>,
    /// The site index.
    pub site: Cell<u8>,
    /// The slot.
    pub slot: Cell<u8>,
    /// The slot player's activity before.
    pub before: Cell<u8>,
    /// The slot player's activity after.
    pub after: Cell<u8>,
    /// I inside, B busy, R refused, S scoped.
    pub mode: Cell<u8>,
}

/// The tests' stand-ins (NULL: X4's own).
#[repr(C)]
pub struct Tests {
    /// X4's routines.
    pub target: Cell<Option<TargetTestFn>>,
    /// The slot's seated ship.
    pub slot_ship: Cell<Option<ShipTestFn>>,
    /// X4's PostEvent.
    pub post: Cell<Option<PostTestFn>>,
    /// The forward of a post to slot k.
    pub tell: Cell<Option<TellTestFn>>,
    /// The setter at a held travel start.
    pub resume: Cell<Option<ResumeTestFn>>,
    /// The scope's entry.
    pub enter: Cell<Option<EnterTestFn>>,
    /// The scope's end.
    pub leave: Cell<Option<LeaveTestFn>>,
    /// X4's two cruise answers.
    pub cruise: Cell<Option<CruiseTestFn>>,
}

/// The module's state.
#[repr(C, align(16))]
pub struct State {
    /// The counters.
    pub counts: Counts,
    /// The rows ring (index = row number % ROWS).
    pub rows: [NoteRow; ROWS],
    /// The tests' stand-ins.
    pub tests: Tests,
}

impl NoteRow {
    /// An empty row.
    const fn empty() -> Self {
        Self {
            tick: Cell::new(0),
            site: Cell::new(0),
            slot: Cell::new(0),
            before: Cell::new(0),
            after: Cell::new(0),
            mode: Cell::new(0),
        }
    }
}

/// The one state of the module.
pub static STATE: State = State {
    counts: Counts {
        calls: [const { AtomicI64::new(0) }; 4],
        slot_calls: [const { AtomicI64::new(0) }; 3],
        scoped: [const { AtomicI64::new(0) }; 3],
        inside: AtomicI64::new(0),
        busy: AtomicI64::new(0),
        refused: AtomicI64::new(0),
        stops: AtomicI64::new(0),
        told: AtomicI64::new(0),
        resumed: AtomicI64::new(0),
        row_count: AtomicI64::new(0),
        cruise_calls: AtomicI64::new(0),
        cruise_slots: AtomicI64::new(0),
    },
    rows: [const { NoteRow::empty() }; ROWS],
    tests: Tests {
        target: Cell::new(None),
        slot_ship: Cell::new(None),
        post: Cell::new(None),
        tell: Cell::new(None),
        resume: Cell::new(None),
        enter: Cell::new(None),
        leave: Cell::new(None),
        cruise: Cell::new(None),
    },
};
