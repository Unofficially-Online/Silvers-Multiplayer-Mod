//! What join IDs keeps in Rust: the stage, the counters and the replay. The kept C writes them by their C names: the
//! stage on the UI thread (arm, its refusals), the counters by Interlocked on X4's load threads; the admission sets
//! skipped; the replay's allocations (kept C join_ids_assign_replay) count into the replay's fields under X4's lock.
use x4::{AtomicI32, AtomicI64, CText, Cell};

/// At most this many IDs in one replay (C's JOIN_IDS_REPLAY_MAX).
pub const REPLAY_MAX: usize = 256;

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
    /// A replay is set up (1) and the routing sends its thread's allocations to it.
    pub replay_on: AtomicI32,
    /// The thread whose allocations the replay takes.
    pub replay_thread: Cell<u32>,
    /// The IDs the replay names, in order.
    pub replay_ids: Cell<[u64; REPLAY_MAX]>,
    /// The IDs the replay's allocations took, in order (the first REPLAY_MAX).
    pub replay_got: Cell<[u64; REPLAY_MAX]>,
    /// How many IDs the replay names.
    pub replay_n: Cell<u32>,
    /// Allocations taken from the replay's list.
    pub replay_done: Cell<u32>,
    /// Allocations past the list (they took the shared head).
    pub replay_other: Cell<u32>,
    /// Allocations among the first n whose ID differs from the named one.
    pub replay_wrong: Cell<u32>,
    /// Replays set up.
    pub replays: AtomicI64,
    /// Replays refused or ended with an allocation not as named.
    pub replay_failures: AtomicI64,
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
    replay_on: AtomicI32::new(0),
    replay_thread: Cell::new(0),
    replay_ids: Cell::new([0; REPLAY_MAX]),
    replay_got: Cell::new([0; REPLAY_MAX]),
    replay_n: Cell::new(0),
    replay_done: Cell::new(0),
    replay_other: Cell::new(0),
    replay_wrong: Cell::new(0),
    replays: AtomicI64::new(0),
    replay_failures: AtomicI64::new(0),
};
