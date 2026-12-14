//! Everything the module keeps, in C's statics' types (the tests read and set them by their C names).
//! Owners: the region thread writes the cache, levels, regions and fields while it holds the try-lock `busy`;
//! the counters are Interlocked (any thread); mode is set by the region camera's Lua switch, reset at its arming.
use x4::{AtomicI32, AtomicI64, Cell};

use super::c_api::{CountTest, TransformFn};
use super::types::{Cache, FIELDS, FieldRow, LEVELS, Level, REGIONS, Region};

/// The module's state (C's qc_* statics).
#[repr(C, align(16))]
pub struct State {
    /// QC_OFF / QC_CHECK / QC_SKIP (types::mode), set by lua_region_camera.
    pub mode: Cell<i32>,
    /// 1 once a quiet entry changed in check mode: the skip is off for the session (Interlocked).
    pub fault: AtomicI32,
    /// A new pass of a store: everything is read again (Interlocked increment, volatile reads).
    pub epoch: AtomicI64,
    /// What the pass has read.
    pub cache: Cache,
    /// The levels chosen in this pass.
    pub levels: [Level; LEVELS],
    /// Tests only: every entry against every region, as before the levels.
    pub every_region: Cell<i32>,
    /// Tests only: a level's number of entries.
    pub count_test: Cell<Option<CountTest>>,
    /// The regions of the pass.
    pub regions: [Region; REGIONS],
    /// The fields of those regions.
    pub fields: [FieldRow; FIELDS],
    /// Entries asked about (Interlocked).
    pub asked: AtomicI64,
    /// Entries found quiet (Interlocked).
    pub quiet: AtomicI64,
    /// Quiet entries not given to X4 (Interlocked).
    pub skipped: AtomicI64,
    /// Entries found active (Interlocked).
    pub active: AtomicI64,
    /// Active entries X4 left as they were (check mode; Interlocked).
    pub active_same: AtomicI64,
    /// Quiet entries X4 changed (check mode; Interlocked).
    pub bad: AtomicI64,
    /// Region list reads (Interlocked).
    pub builds: AtomicI64,
    /// Calls without the pass's reader registration (Interlocked).
    pub no_reader: AtomicI64,
    /// Lists too long for the tables (Interlocked).
    pub no_room: AtomicI64,
    /// Lists that could not be read (Interlocked).
    pub no_list: AtomicI64,
    /// Fields read (Interlocked).
    pub field_reads: AtomicI64,
    /// The most regions one list had (volatile).
    pub most_regions: AtomicI32,
    /// The most fields one pass read (volatile).
    pub most_fields: AtomicI32,
    /// 1 while a pass reads the tables (try-lock by compare-and-swap).
    pub busy: AtomicI32,
    /// Calls that found the try-lock taken (Interlocked).
    pub contended: AtomicI64,
    /// Tests only: in place of X4's region transform.
    pub transform_test: Cell<Option<TransformFn>>,
}

/// The one instance.
pub static STATE: State = State {
    mode: Cell::new(0),
    fault: AtomicI32::new(0),
    epoch: AtomicI64::new(0),
    cache: Cache::empty(),
    levels: [const { Level::empty() }; LEVELS],
    every_region: Cell::new(0),
    count_test: Cell::new(None),
    regions: [const { Region::empty() }; REGIONS],
    fields: [const { FieldRow::empty() }; FIELDS],
    asked: AtomicI64::new(0),
    quiet: AtomicI64::new(0),
    skipped: AtomicI64::new(0),
    active: AtomicI64::new(0),
    active_same: AtomicI64::new(0),
    bad: AtomicI64::new(0),
    builds: AtomicI64::new(0),
    no_reader: AtomicI64::new(0),
    no_room: AtomicI64::new(0),
    no_list: AtomicI64::new(0),
    field_reads: AtomicI64::new(0),
    most_regions: AtomicI32::new(0),
    most_fields: AtomicI32::new(0),
    busy: AtomicI32::new(0),
    contended: AtomicI64::new(0),
    transform_test: Cell::new(None),
};
