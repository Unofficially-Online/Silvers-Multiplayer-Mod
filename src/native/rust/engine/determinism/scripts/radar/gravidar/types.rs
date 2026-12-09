//! Gravidar's constants, X4's call signatures and the records (C: determinism/scripts/radar/gravidar/types.h).
use x4::Cell;
use x4::c::Opaque;

/// The per-slot arrays' length (C's ACTOR_CAPACITY, registry's; compared with C at start).
pub const ACTOR_CAPACITY: usize = 30;
/// Contacts copied from one X4 contact vector at most (C's GRAVIDAR_CONTACT_LIMIT).
pub const CONTACT_LIMIT: usize = 256;
/// Contact sets in one sample: old primary, old secondary, input primary, input secondary, applied primary,
/// applied secondary, added primary, added secondary.
pub const SAMPLE_SETS: usize = 8;
/// Saved IDs the contact watch follows at most (C's GRAVIDAR_WATCH_MAX).
pub const WATCH_MAX: usize = 8;
/// Rows the contact watch keeps (C's GRAVIDAR_WATCH_RING).
pub const WATCH_RING: usize = 128;
/// The seed domain of the radar thread's word for one pass ("GRAVFRME").
pub const FRAME_DOMAIN: u64 = 0x4752_4156_4652_4d45;
/// The seed domain of a fixture actor's unit apply ("RADARUNI").
pub const FIXTURE_DOMAIN: u64 = 0x5241_4441_5255_4e49;
/// The seed domain of a keyed unit apply ("GRAVIDAR").
pub const UNIT_DOMAIN: u64 = 0x4752_4156_4944_4152;
/// How long the boot drain waits for an idle worker, in milliseconds.
pub const BOOT_DRAIN_WAIT_MS: u32 = 5000;

/// X4's Gravidar publish: (worker, reset) (C's gravidar_publish_fn).
pub type PublishFn = extern "C" fn(Opaque, u8);
/// X4's apply of a scan entry to an active unit, slot 7: (unit, queue, result) (C's gravidar_unit_fn).
pub type UnitFn = extern "C" fn(Opaque, Opaque, Opaque);
/// X4's unit lookup: (worker, runtime ID) -> unit (C's lookup_fn).
pub type FindUnitFn = extern "C" fn(Opaque, u64) -> Opaque;

/// The overlap's modes (C's GRAVIDAR_OVERLAP_*): where the radar pass is published.
pub mod overlap {
    /// No overlap: the gated frame publishes and waits.
    pub const OFF: i32 = 0;
    /// The gated frame publishes, the pass is joined after the pathing join.
    pub const EARLY: i32 = 1;
    /// Published right before the pathing release.
    pub const PASS: i32 = 2;
    /// At the pass point, kicked and joined at once (diagnostic).
    pub const BEFORE: i32 = 3;
    /// At the pass point, held by the worker lock until the pathing pass is joined (diagnostic).
    pub const AFTER: i32 = 4;
    /// At the pass point, the worker lock held over the publish until the shadow window is open.
    pub const SHADOW: i32 = 5;

    /// A mode published at the pass point (C's GRAVIDAR_OVERLAP_AT_PASS).
    pub fn at_pass(mode: i32) -> bool {
        (PASS..=SHADOW).contains(&mode)
    }
}

/// A contact's kind in the watch's sets (C's GRAVIDAR_WATCH_*).
pub mod watch_class {
    /// A saved ID.
    pub const SAVED: u64 = 0;
    /// A created ID (portable keys on).
    pub const CREATED: u64 = 1;
    /// No portable key: the runtime ID, local to this client.
    pub const UNMAPPED: u64 = 2;
}

/// The portable key kinds of world_identity (C's WORLD_KEY_*; compared with C at start).
pub mod world_key {
    /// A saved ID.
    pub const SAVED: u32 = 0;
    /// A created ID.
    pub const CREATED: u32 = 1;
    /// No portable key.
    pub const NONE: u32 = 2;
}

/// One contact vector copied (C's gravidar_contacts): written by the thread that copies it, read by the rows.
#[repr(C)]
pub struct ContactsCells {
    /// 1 when the vector was there and read.
    pub present: Cell<u32>,
    /// IDs copied.
    pub count: Cell<u32>,
    /// The runtime IDs, in X4's order.
    pub ids: Cell<[u64; CONTACT_LIMIT]>,
}

x4::cell_struct!(ContactsCells { present, count, ids });

impl ContactsCells {
    /// An empty set (C's zeroed static).
    pub const fn new() -> Self {
        Self { present: Cell::new(0), count: Cell::new(0), ids: Cell::new([0; CONTACT_LIMIT]) }
    }
}

/// One fixture actor's last unit apply (C's gravidar_sample): written by the Gravidar thread in gravidar_unit
/// (the UI thread at registration does not touch it), read by the Lua rows.
#[repr(C)]
pub struct SampleCells {
    /// The tick of the calls counted.
    pub tick: Cell<u64>,
    /// Applies in that tick.
    pub calls: Cell<u64>,
    /// The radar thread's game time at the apply, its bits.
    pub time: Cell<u64>,
    /// The unit's three scan times before the apply, their bits.
    pub before: Cell<[u64; 3]>,
    /// The unit's three scan times after the apply, their bits.
    pub after: Cell<[u64; 3]>,
    /// The thread's word as X4's apply began.
    pub rng_before: Cell<u64>,
    /// The thread's word as X4's apply returned.
    pub rng_after: Cell<u64>,
    /// The contact sets (SAMPLE_SETS), read-only copies; raw IDs are local diagnostics.
    pub contacts: [ContactsCells; SAMPLE_SETS],
}

x4::cell_struct!(SampleCells { tick, calls, time, before, after, rng_before, rng_after, contacts });

impl SampleCells {
    /// An empty sample (C's zeroed static).
    pub const fn new() -> Self {
        Self {
            tick: Cell::new(0),
            calls: Cell::new(0),
            time: Cell::new(0),
            before: Cell::new([0; 3]),
            after: Cell::new([0; 3]),
            rng_before: Cell::new(0),
            rng_after: Cell::new(0),
            contacts: [const { ContactsCells::new() }; SAMPLE_SETS],
        }
    }
}

/// One set of the contact watch (C's gravidar_watch_set_t): portable keys sorted by (kind, key).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct WatchSet {
    /// 1 when the vector was there.
    pub present: u32,
    /// Keys in the set.
    pub count: u32,
    /// The keys (or runtime IDs for UNMAPPED).
    pub ids: [u64; CONTACT_LIMIT],
    /// Each key's kind (watch_class).
    pub klass: [u8; CONTACT_LIMIT],
}

/// One row of the contact watch (C's gravidar_watch_row_t): one keyed apply of a watched unit.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct WatchRow {
    /// The tick of the apply.
    pub tick: u64,
    /// The unit's saved ID.
    pub unit: u64,
    /// The apply's number for this unit in this tick (1-based).
    pub ordinal: u64,
    /// 1 when every set was read.
    pub ok: u32,
    /// The sample's SAMPLE_SETS sets, mapped.
    pub sets: [WatchSet; SAMPLE_SETS],
}

impl WatchRow {
    /// An empty row (C's zeroed static).
    pub const EMPTY: WatchRow = WatchRow {
        tick: 0,
        unit: 0,
        ordinal: 0,
        ok: 0,
        sets: [WatchSet { present: 0, count: 0, ids: [0; CONTACT_LIMIT], klass: [0; CONTACT_LIMIT] };
            SAMPLE_SETS],
    };
}
