//! Actor all's constants, paths, tally fields and records (C: determinism/random/actor_all/types.h).
use x4::{AtomicU64, Cell};

/// Tally shards: one per thread, the last shared by the threads past it.
pub const SHARDS: usize = 64;
/// The per-tick ordinal table's size (a power of two).
pub const ORDINALS: usize = 16384;
/// Slots probed in the ordinal table before it counts as full.
pub const PROBES: u32 = 64;
/// Generator steps counted before a scope's draws are called unknown.
pub const STEP_CAP: u32 = 1024;
/// One call in TIMED_MASK + 1 per thread is timed.
pub const TIMED_MASK: u32 = 15;
/// Scope rows kept in the ring.
pub const ROW_RING: usize = 16384;
/// A scope's draws above the cap (C's UINT32_MAX).
pub const UNKNOWN_DRAWS: u32 = u32::MAX;
/// The golden-ratio constant the draw sum multiplies the draws by (ours).
pub const DRAWS_SPREAD: u64 = 0x9e37_79b9_7f4a_7c15;

/// The paths a keyed scope opens on (C's ACTOR_ALL_SHIP..ACTOR_ALL_WEAPON), the index of a shard's tallies.
pub mod path {
    /// A ship's Move (simulation thread).
    pub const SHIP: usize = 0;
    /// A pathing Agent update (any thread).
    pub const AGENT: usize = 1;
    /// A steering update outside an agent scope.
    pub const FLIGHT: usize = 2;
    /// Navigation upkeep outside a ship scope.
    pub const NAV: usize = 3;
    /// A weapon's Move outside a ship scope.
    pub const WEAPON: usize = 4;
    /// How many paths.
    pub const PATHS: usize = 5;
}

/// The tallies of one path (C's AA_KEYED..AA_TICKS), the index of a shard's fields.
pub mod field {
    /// Scopes keyed.
    pub const KEYED: usize = 0;
    /// Calls inside an open scope (they continue its stream).
    pub const NESTED: usize = 1;
    /// Calls of actors without a portable ID (the thread's word).
    pub const UNMAPPED: usize = 2;
    /// Keyed scopes of created actors.
    pub const CREATED: usize = 3;
    /// Keyed scopes that drew.
    pub const DRAWN: usize = 4;
    /// Their draws.
    pub const DRAWS: usize = 5;
    /// Scopes whose draws passed the cap.
    pub const UNKNOWN: usize = 6;
    /// Order-free sum of the scopes' seeds.
    pub const KEYSET: usize = 7;
    /// Order-free sum of the seeds with their draws.
    pub const DRAWSET: usize = 8;
    /// Timed scopes.
    pub const TIMED: usize = 9;
    /// Their time stamp counter ticks.
    pub const TICKS: usize = 10;
    /// How many fields.
    pub const FIELDS: usize = 11;
}

/// The paths' names in rows.
pub const NAMES: [&str; path::PATHS] = ["ship", "agent", "flight", "nav", "weapon"];
/// The paths' seed domains ("X4LASHIP", "X4LAAGNT", "X4LAFLIT", "X4LANAVU", "X4LAWEAP").
pub const DOMAINS: [u64; path::PATHS] = [
    0x5834_4c41_5348_4950,
    0x5834_4c41_4147_4e54,
    0x5834_4c41_464c_4954,
    0x5834_4c41_4e41_5655,
    0x5834_4c41_5745_4150,
];

/// One thread's tallies (C's actor_all_shard, 64-byte aligned): plain adds by its owner, interlocked in the last.
#[repr(C, align(64))]
pub struct Shard {
    /// Tallies by path and field.
    pub v: [[AtomicU64; field::FIELDS]; path::PATHS],
}
x4::cell_struct!(Shard { v });

impl Shard {
    /// A zeroed shard.
    pub const fn new() -> Self {
        Self { v: [const { [const { AtomicU64::new(0) }; field::FIELDS] }; path::PATHS] }
    }
}

/// One (path, ID)'s ordinal this tick (C's actor_all_slot); a slot of an older epoch is free.
#[repr(C)]
pub struct Slot {
    /// The actor's portable ID.
    pub id: Cell<u64>,
    /// The path.
    pub path: Cell<u32>,
    /// Its scopes this tick.
    pub count: Cell<u32>,
    /// The tick epoch the slot belongs to.
    pub epoch: Cell<u32>,
}
x4::cell_struct!(Slot { id, path, count, epoch });

impl Slot {
    /// A free slot.
    pub const fn new() -> Self {
        Self { id: Cell::new(0), path: Cell::new(0), count: Cell::new(0), epoch: Cell::new(0) }
    }
}

/// One keyed scope that drew (C's actor_all_row_t).
#[repr(C)]
pub struct ScopeRow {
    /// The tick.
    pub tick: Cell<u64>,
    /// The actor's portable ID.
    pub id: Cell<u64>,
    /// The path.
    pub path: Cell<u32>,
    /// Its draws (UNKNOWN_DRAWS above the cap).
    pub draws: Cell<u32>,
}
x4::cell_struct!(ScopeRow { tick, id, path, draws });

impl ScopeRow {
    /// An empty row.
    pub const fn new() -> Self {
        Self { tick: Cell::new(0), id: Cell::new(0), path: Cell::new(0), draws: Cell::new(0) }
    }
}
