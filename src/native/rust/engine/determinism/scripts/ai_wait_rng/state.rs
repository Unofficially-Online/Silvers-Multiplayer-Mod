//! What AI wait RNG keeps. Arming and restore: the frame thread; the tables, sums and the gap trace: the loading
//! thread inside X4's Reattach calls (one at a time); the counters and the ring index: interlocked.
use x4::{AtomicI32, AtomicI64, Cell};

use super::c_api::{WordSource, thread_word};
use super::types::{NAMES, Name, RING, RestoreRow, Slot, TABLE};

/// The module's state.
#[repr(C, align(16))]
pub struct State {
    /// 1 while restores are keyed (InterlockedExchange; read by every call).
    pub active: AtomicI32,
    /// 1 once arming succeeded (frame thread).
    pub armed: Cell<i32>,
    /// 1 once the restore at the stop found the entry given back.
    pub restored: Cell<i32>,
    /// 1 when arming found world wait's entry already ours (installed by another arming).
    pub shared: Cell<i32>,
    /// The per-tick ordinal table (loading thread).
    pub slots: [Slot; TABLE],
    /// The slots claimed in `slots_tick`, in claim order.
    pub used_index: Cell<[u32; TABLE]>,
    /// How many of `used_index` are set.
    pub used_count: Cell<u32>,
    /// Script names by hash (first writer wins).
    pub names: [Name; NAMES],
    /// One row per keyed restore, by the interlocked `cursor`.
    pub ring: [RestoreRow; RING],
    /// The tick the ordinal table belongs to (u64::MAX: none yet).
    pub slots_tick: Cell<u64>,
    /// The tick of the gap trace's previous restore (u64::MAX: none yet).
    pub last_tick: Cell<u64>,
    /// The thread word after the previous restore of the gap trace.
    pub last: Cell<u64>,
    /// Generator steps of all keyed restores whose steps are known.
    pub draws: Cell<u64>,
    /// Sum of the mixed keys.
    pub keyset: Cell<u64>,
    /// Sum of the mixed keys with their draw counts.
    pub drawset: Cell<u64>,
    /// Sum of the mixed keys with their wake deadlines.
    pub dueset: Cell<u64>,
    /// Generator steps between restores of one thread in one tick.
    pub gap_draws: Cell<u64>,
    /// The thread of the gap trace's previous restore.
    pub last_thread: Cell<u32>,
    /// Every call of the keyed path.
    pub calls: AtomicI64,
    /// Restores that ran with a key.
    pub keyed: AtomicI64,
    /// Calls while not active.
    pub passed: AtomicI64,
    /// Calls from another caller than the load importer.
    pub foreign: AtomicI64,
    /// Restores whose owner has no saved ID.
    pub unmapped: AtomicI64,
    /// Keyed restores off the frame thread.
    pub threads: AtomicI64,
    /// Restores the ordinal table had no slot for.
    pub table_full: AtomicI64,
    /// Keyed restores that drew nothing.
    pub nodraw: AtomicI64,
    /// Keyed restores whose draws are not known.
    pub draws_unknown: AtomicI64,
    /// Gaps measured between restores.
    pub gaps: AtomicI64,
    /// Gaps whose steps are not known.
    pub gap_unknown: AtomicI64,
    /// Rows written (the next row's index).
    pub cursor: AtomicI64,
    /// Failures: an unreadable Wait, a full table, an unwound call, an unreadable deadline (stop 88).
    pub failures: AtomicI64,
    /// Where the loading thread's word comes from (a seam the offline tests set).
    pub word: Cell<Option<WordSource>>,
}

/// The one state.
pub static STATE: State = State {
    active: AtomicI32::new(0),
    armed: Cell::new(0),
    restored: Cell::new(0),
    shared: Cell::new(0),
    slots: [const { Slot::new() }; TABLE],
    used_index: Cell::new([0; TABLE]),
    used_count: Cell::new(0),
    names: [const { Name::new() }; NAMES],
    ring: [const { RestoreRow::new() }; RING],
    slots_tick: Cell::new(u64::MAX),
    last_tick: Cell::new(u64::MAX),
    last: Cell::new(0),
    draws: Cell::new(0),
    keyset: Cell::new(0),
    drawset: Cell::new(0),
    dueset: Cell::new(0),
    gap_draws: Cell::new(0),
    last_thread: Cell::new(0),
    calls: AtomicI64::new(0),
    keyed: AtomicI64::new(0),
    passed: AtomicI64::new(0),
    foreign: AtomicI64::new(0),
    unmapped: AtomicI64::new(0),
    threads: AtomicI64::new(0),
    table_full: AtomicI64::new(0),
    nodraw: AtomicI64::new(0),
    draws_unknown: AtomicI64::new(0),
    gaps: AtomicI64::new(0),
    gap_unknown: AtomicI64::new(0),
    cursor: AtomicI64::new(0),
    failures: AtomicI64::new(0),
    word: Cell::new(Some(thread_word)),
};
