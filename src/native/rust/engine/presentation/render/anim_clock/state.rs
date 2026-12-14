//! What anim clock keeps: installed and why (the kept C arm and stop write them), the status counters (any sampler
//! thread, atomic as C's Interlocked; the kept advance counts most), the rules' switches and seams, the held
//! samples' ring (the kept advance writes it), and the definitions rule 'events' has read (a hash by address under
//! the SRW lock).
use core::ffi::{c_int, c_uint};
use core::sync::atomic::AtomicI64;

use x4::sync::SrwLock;
use x4::{CText, Cell};

use super::c_api::{LocalTest, OwnerTest};
use super::types::{DEFINITIONS, Definition, HoldRow};

/// The module's state.
#[repr(C, align(16))]
pub struct State {
    /// The site and the picks jump to the stubs (the kept C install writes it).
    pub installed: Cell<c_int>,
    /// Why arming failed ("-" when it did not).
    pub why: Cell<CText>,
    /// Why the per-tick check stopped ("-" when it did not).
    pub check_why: Cell<CText>,
    /// Advances.
    pub calls: AtomicI64,
    /// Advances that moved the thread's time back to the end.
    pub earlier: AtomicI64,
    /// Advances that moved it on to the end.
    pub later: AtomicI64,
    /// Advances at the thread's own time.
    pub same: AtomicI64,
    /// Advances without the thread's time or a finite end: X4's call as it was.
    pub native: AtomicI64,
    /// Samples held: ahead of the simulation.
    pub held: AtomicI64,
    /// A client's own samples held.
    pub local: AtomicI64,
    /// Of those, by rule 'events' with nobody waiting.
    pub local_events: AtomicI64,
    /// Event-driven units of another owner class, passed.
    pub events_passed: AtomicI64,
    /// Catch-ups.
    pub catchups: AtomicI64,
    /// Units sampled by a catch-up.
    pub caught: AtomicI64,
    /// Keyed picks.
    pub picks: AtomicI64,
    /// Picks drawn natively (no portable key).
    pub picks_local: AtomicI64,
    /// Self-loops fast-forwarded.
    pub forwarded: AtomicI64,
    /// Iterations skipped by them.
    pub loops_skipped: AtomicI64,
    /// Tests: the context.
    pub local_test: Cell<Option<LocalTest>>,
    /// native_gate_anim_clock_present: the render pass inside a presentation scope is drawn too.
    pub present_render: Cell<c_int>,
    /// The held samples' rows (the kept C arm allocates them).
    pub hold_ring: Cell<*mut HoldRow>,
    /// Held samples' rows written.
    pub hold_rows: AtomicI64,
    /// The rule for a client's own samples: 0 'ends', 1 'any', 2 'next', 3 'events'.
    pub local_rule: Cell<c_int>,
    /// native_gate_anim_clock_rest: a sequence at rest is answered at once.
    pub rest: Cell<c_int>,
    /// Answers at rest.
    pub rests: AtomicI64,
    /// The kept definitions (a hash by address).
    pub definitions: [Definition; DEFINITIONS],
    /// The slots in the order they were filled.
    pub definition_order: Cell<[u16; DEFINITIONS]>,
    /// Definitions kept.
    pub definition_count: Cell<c_uint>,
    /// The table's lock.
    pub definitions_lock: SrwLock,
    /// Tests: in place of the registry.
    pub owner_test: Cell<Option<OwnerTest>>,
}

/// The one state.
pub static STATE: State = State {
    installed: Cell::new(0),
    why: Cell::new(CText::of(c"-")),
    check_why: Cell::new(CText::of(c"-")),
    calls: AtomicI64::new(0),
    earlier: AtomicI64::new(0),
    later: AtomicI64::new(0),
    same: AtomicI64::new(0),
    native: AtomicI64::new(0),
    held: AtomicI64::new(0),
    local: AtomicI64::new(0),
    local_events: AtomicI64::new(0),
    events_passed: AtomicI64::new(0),
    catchups: AtomicI64::new(0),
    caught: AtomicI64::new(0),
    picks: AtomicI64::new(0),
    picks_local: AtomicI64::new(0),
    forwarded: AtomicI64::new(0),
    loops_skipped: AtomicI64::new(0),
    local_test: Cell::new(None),
    present_render: Cell::new(0),
    hold_ring: Cell::new(core::ptr::null_mut()),
    hold_rows: AtomicI64::new(0),
    local_rule: Cell::new(1),
    rest: Cell::new(0),
    rests: AtomicI64::new(0),
    definitions: [const { Definition::new() }; DEFINITIONS],
    definition_order: Cell::new([0; DEFINITIONS]),
    definition_count: Cell::new(0),
    definitions_lock: SrwLock::new(),
    owner_test: Cell::new(None),
};
