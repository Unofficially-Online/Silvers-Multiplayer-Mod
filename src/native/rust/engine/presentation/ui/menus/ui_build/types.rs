//! The batch format's numbers, a received batch, a refusal and X4's functions as C lays them out (ui_build/types.h).
use core::ffi::{c_char, c_uint, c_void};

use x4::CText;

/// A part's head: sequence, index, count (UIBUILD_PART_HEAD).
pub const PART_HEAD: usize = 3;
/// The bytes an event of the replay's queue carries (ui_replay's UIREP_EVENT_FIT).
pub const EVENT_FIT: usize = 160;
/// The largest event of the replay's queue (ui_replay's UIREP_EVENT_MAX).
pub const EVENT_MAX: usize = 200;
/// A part's batch bytes (UIBUILD_PART_DATA).
pub const PART_DATA: usize = EVENT_FIT - PART_HEAD;
/// The most parts of one batch (UIBUILD_PARTS_MAX).
pub const PARTS_MAX: usize = 48;
/// The largest batch (UIBUILD_BATCH_MAX).
pub const BATCH_MAX: usize = PARTS_MAX * PART_DATA;
/// The batch format's version (UIBUILD_VERSION).
pub const VERSION: u8 = 1;
/// A batch's head: version, record count (UIBUILD_HEAD).
pub const HEAD: usize = 2;
/// The most records of one batch (UIBUILD_RECORDS_MAX).
pub const RECORDS_MAX: usize = 32;
/// The most string literals of one batch (UIBUILD_STRINGS_MAX).
pub const STRINGS_MAX: usize = 250;
/// The refusals' ring (UIBUILD_RING).
pub const RING: usize = 32;
/// The highest Lua record ID (UIBUILD_LUA_MAX).
pub const LUA_MAX: u32 = 4;
/// The longest faction ID of a slot (UIBUILD_FACTION_ID).
pub const FACTION_ID: usize = 48;
/// A slot's faction ID with its terminating zero (UIBUILD_FACTION_ID_BYTES).
pub const FACTION_ID_BYTES: usize = FACTION_ID + 1;
/// The record reader's arena: four batches (UIBUILD_ARENA_BYTES).
pub const ARENA_BYTES: usize = BATCH_MAX * 4;
/// The claims of ui_build/c_shared.h (UIBUILD_CLAIMS).
pub const CLAIMS: usize = 38;
/// The player slots (pilot_inputs' PILOT_SLOTS).
pub const SLOTS: usize = 8;
/// The UI guard's table size (ui_guard's UIGUARD_MAX).
pub const GUARD_MAX: usize = 320;
/// The replay's queue size (ui_replay's UIREP_QUEUE).
pub const QUEUE: u32 = 64;
/// The replay op of a batch part (ui_replay's UIBUILD_OP_PART).
pub const OP_PART: u32 = 0x50;
/// The build family's bit (ui_replay's UIREP_FAMILY_BUILD).
pub const FAMILY_BUILD: u32 = 4096;
/// The assets family's bit (ui_replay's UIREP_FAMILY_ASSETS).
pub const FAMILY_ASSETS: u32 = 8192;
/// The two families this module claims for (UIBUILD_FAMILIES).
pub const FAMILIES: u32 = FAMILY_BUILD | FAMILY_ASSETS;
/// The seed of a batch's hash and the frame receipt's fold: "UIBUILD1".
pub const HASH_SEED: u64 = 0x5549_4255_4944_4231;

/// A slot's received batch: nothing (UIBUILD_RX_IDLE).
pub const RX_IDLE: u8 = 0;
/// Parts arriving (UIBUILD_RX_PARTS).
pub const RX_PARTS: u8 = 1;
/// Whole and checked, records to run (UIBUILD_RX_READY).
pub const RX_READY: u8 = 2;
/// A Lua record out to the Lua core (UIBUILD_RX_LUA).
pub const RX_LUA: u8 = 3;

/// Where a claimed function is (tests: stand-ins).
pub type EntryFn = extern "C" fn(c_uint) -> *mut c_void;
/// GetBuildPlotSize / GetBuildPlotCenterOffset: (hidden Coord3D pointer, station) -> the hidden pointer.
pub type CoordFn = extern "C" fn(*mut c_void, u64) -> *mut c_void;

/// X4's functions this family calls (C's uibuild_fns).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Fns {
    /// Where a claimed function is; None: the guard table's entry in X4.
    pub entry: Option<EntryFn>,
    /// GetBuildPlotSize.
    pub plot_size: Option<CoordFn>,
    /// GetBuildPlotCenterOffset.
    pub plot_center: Option<CoordFn>,
}

impl Fns {
    /// None bound (C's static storage).
    pub const EMPTY: Fns = Fns { entry: None, plot_size: None, plot_center: None };
}

/// A refusal in the ring: its tick, what was refused and why (C's uibuild_refusal).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Refusal {
    /// The tick it happened at.
    pub tick: u64,
    /// The claim or "batch".
    pub what: CText,
    /// Why.
    pub why: CText,
}

impl Refusal {
    /// An empty entry (C's static storage).
    pub const EMPTY: Refusal =
        Refusal { tick: 0, what: CText::from_c(core::ptr::null()), why: CText::from_c(core::ptr::null()) };
}

/// A slot's received batch (C's uibuild_rx): its state, parts, the records' answers, strings, hash.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Rx {
    /// RX_IDLE, RX_PARTS, RX_READY or RX_LUA.
    pub state: u8,
    /// The batch's sequence.
    pub seq: u8,
    /// Its part count.
    pub count: u8,
    /// The next part expected.
    pub next: u8,
    /// Bytes received.
    pub length: c_uint,
    /// The batch.
    pub buf: [u8; BATCH_MAX],
    /// The next record's place.
    pub at: c_uint,
    /// The next record's index.
    pub record: c_uint,
    /// The batch's record count.
    pub records: c_uint,
    /// Each record's answer.
    pub results: [u64; RECORDS_MAX],
    /// Each record's outcome: 1 ran, 2 skipped, 3 a Lua record that failed.
    pub ran: [u8; RECORDS_MAX],
    /// String literals read so far.
    pub strings: c_uint,
    /// Each literal's place in the pool.
    pub string_at: [c_uint; STRINGS_MAX],
    /// The literals.
    pub pool: [c_char; BATCH_MAX],
    /// The pool's bytes used.
    pub pool_length: c_uint,
    /// The batch's hash and every answer folded in.
    pub hash: u64,
}

impl Rx {
    /// Nothing received (C's memset to 0).
    pub const EMPTY: Rx = Rx {
        state: RX_IDLE,
        seq: 0,
        count: 0,
        next: 0,
        length: 0,
        buf: [0; BATCH_MAX],
        at: 0,
        record: 0,
        records: 0,
        results: [0; RECORDS_MAX],
        ran: [0; RECORDS_MAX],
        strings: 0,
        string_at: [0; STRINGS_MAX],
        pool: [0; BATCH_MAX],
        pool_length: 0,
        hash: 0,
    };
}

/// The reader's arena, 16-aligned as C's `__attribute__((aligned(16)))`.
#[repr(C, align(16))]
pub struct Arena(pub x4::Cell<[u8; ARENA_BYTES]>);
