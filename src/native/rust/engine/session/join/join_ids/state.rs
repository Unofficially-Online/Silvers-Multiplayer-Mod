//! What join IDs keeps in Rust: the stage and the counters. The kept C writes them by their C names: the stage on
//! the UI thread (arm, its refusals), the counters by Interlocked on X4's load threads; the admission sets skipped.
use x4::{AtomicI64, CText, Cell};

/// The module's state (C's join_ids_stage and its counters).
#[repr(C, align(16))]
pub struct State {
    /// The status's stage: "idle", "armed" or the reason a step refused (C's join_ids_fail).
    pub stage: Cell<CText>,
    /// Component nodes noted by the import's hook.
    pub nodes: AtomicI64,
    /// Connection nodes noted by the import's hook.
    pub conns: AtomicI64,
    /// Nodes without a readable saved ID.
    pub noid: AtomicI64,
    /// Saved objects placed in their saved slot.
    pub placed: AtomicI64,
    /// Saved objects whose slot was not free for them (they took the load list).
    pub refused: AtomicI64,
    /// Saved objects whose imported ID equals the save's.
    pub equal: AtomicI64,
    /// Saved objects whose imported ID differs.
    pub other: AtomicI64,
    /// Blocks appended to the shared list before the load.
    pub appended: AtomicI64,
    /// Free slots the head skipped at the admission.
    pub skipped: AtomicI64,
}

/// The one state.
pub static STATE: State = State {
    stage: Cell::new(CText::of(c"idle")),
    nodes: AtomicI64::new(0),
    conns: AtomicI64::new(0),
    noid: AtomicI64::new(0),
    placed: AtomicI64::new(0),
    refused: AtomicI64::new(0),
    equal: AtomicI64::new(0),
    other: AtomicI64::new(0),
    appended: AtomicI64::new(0),
    skipped: AtomicI64::new(0),
};
