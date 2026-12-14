//! What actor all keeps. Shards: each thread its own (the last shared, interlocked); ship scopes, the ordinal
//! table and the frame fold: the simulation thread and the main thread at the boundary (workers joined); rows: any
//! thread through an interlocked index. Thread-locals C neighbours touch live in C (actor_all/c_shared.h).
use x4::{AtomicI32, AtomicI64, Cell, ThreadLocal};

use super::types::{DOMAINS, ORDINALS, ROW_RING, SHARDS, ScopeRow, Shard, Slot, field::FIELDS, path::PATHS};

/// The module's state.
#[repr(C, align(16))]
pub struct State {
    /// Per-thread tallies.
    pub shards: [Shard; SHARDS],
    /// The next shard to hand out (InterlockedIncrement).
    pub shard_next: AtomicI32,
    /// Tallies summed over the shards at the last fold.
    pub total: Cell<[[u64; FIELDS]; PATHS]>,
    /// The last folded frame's tallies (total minus the fold before).
    pub frame_delta: Cell<[[u64; FIELDS]; PATHS]>,
    /// The tick of the last fold.
    pub frame_tick: Cell<u64>,
    /// Folds so far.
    pub frames: Cell<u64>,
    /// Ordinal lookups that found the table full.
    pub table_full: Cell<u64>,
    /// 1 while armed (InterlockedExchange; read by every scope).
    pub armed: AtomicI32,
    /// Scopes an exception unwound.
    pub failures: AtomicI64,
    /// Open ship-side scopes on the simulation thread (ship, nav, weapon; nav_player and ship.h read it).
    pub ship_depth: Cell<u32>,
    /// The per-tick ordinal table.
    pub slots: [Slot; ORDINALS],
    /// The table's current epoch (a slot of another epoch is free).
    pub epoch: Cell<u32>,
    /// The tick the epoch belongs to.
    pub epoch_tick: Cell<u64>,
    /// The time stamp counter at arming (status cost).
    pub tsc0: Cell<u64>,
    /// The performance counter at arming (status cost; C's LARGE_INTEGER QuadPart).
    pub qpc0: Cell<i64>,
    /// Scope rows (diagnostic).
    pub ring: [ScopeRow; ROW_RING],
    /// Rows written so far.
    pub rows: AtomicI64,
    /// 1 while scope rows are kept.
    pub rows_armed: AtomicI32,
    /// The paths' seed domains; never written: C's const table (tests read it).
    pub domains: Cell<[u64; PATHS]>,
}

/// The one state.
pub static STATE: State = State {
    shards: [const { Shard::new() }; SHARDS],
    shard_next: AtomicI32::new(0),
    total: Cell::new([[0; FIELDS]; PATHS]),
    frame_delta: Cell::new([[0; FIELDS]; PATHS]),
    frame_tick: Cell::new(0),
    frames: Cell::new(0),
    table_full: Cell::new(0),
    armed: AtomicI32::new(0),
    failures: AtomicI64::new(0),
    ship_depth: Cell::new(0),
    slots: [const { Slot::new() }; ORDINALS],
    epoch: Cell::new(0),
    epoch_tick: Cell::new(u64::MAX),
    tsc0: Cell::new(0),
    qpc0: Cell::new(0),
    ring: [const { ScopeRow::new() }; ROW_RING],
    rows: AtomicI64::new(0),
    rows_armed: AtomicI32::new(0),
    domains: Cell::new(DOMAINS),
};

/// This thread's shard index (-1 until its first tally).
pub static SHARD_SLOT: ThreadLocal<i32> = ThreadLocal::new(-1);
/// This thread's call counter for the one-in-16 timing.
pub static TIMER: ThreadLocal<u32> = ThreadLocal::new(0);
