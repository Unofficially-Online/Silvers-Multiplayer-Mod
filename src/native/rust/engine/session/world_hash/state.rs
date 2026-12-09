//! The census's own state (C: the statics of session/world_hash/items.h, row.h, capture.h): one cell per C
//! variable. The kept C part (roots.h, table.h, record.h) reads and writes most of it under its C names; every
//! cell is written on the UI thread at a step boundary, except where a field says otherwise.
use x4::{Address, CText, Cell};

use super::c_api::{FindFn, ItemNote};
use super::types::{BankPhase, CLASS_CACHE, ClassCache, WATCH_MAX, Watch};

/// The census's counters and the published capture's identity.
#[repr(C)]
pub struct Census {
    /// Saved rows in the table (C: world_hash_count; table.h writes it at the first capture).
    pub count: Cell<u32>,
    /// Created rows (world_hash_created_count; table.h and created_capture_rows write it).
    pub created_count: Cell<u32>,
    /// Rows whose hashes changed in the last capture (world_hash_changes; roots.h counts).
    pub changes: Cell<u32>,
    /// Present objects in the last capture (world_hash_alive).
    pub alive: Cell<u32>,
    /// Rows without a readable class bitmap (world_hash_class_unknown).
    pub class_unknown: Cell<u32>,
    /// Rows with a controller the census does not decode (world_hash_motion_unknown).
    pub motion_unknown: Cell<u32>,
    /// Rows with a reference without a portable key (world_hash_parent_unknown).
    pub parent_unknown: Cell<u32>,
    /// The tick of the last published capture (world_hash_tick).
    pub tick: Cell<u64>,
    /// Published captures (world_hash_scans).
    pub scans: Cell<u64>,
    /// Failed captures; one stops every later capture (world_hash_failures; Lua methods count too).
    pub failures: Cell<u64>,
    /// The saved key of the row being read when a capture failed (world_hash_failure_id).
    pub failure_id: Cell<u64>,
    /// The capture schema: 1, or 2 with the navigation fields (world_hash_schema).
    pub schema: Cell<u32>,
    /// The last check a capture reached (world_hash_stage).
    pub stage: Cell<CText>,
    /// Runtime-made temp zones without a parent read as gone (world_hash_dead_zones).
    pub dead_zones: Cell<u64>,
    /// Objects whose lifecycle says dead, read as absent (world_hash_dead_skipped).
    pub dead_skipped: Cell<u64>,
}

/// The vtable class cache (C: world_classes, world_class_count).
#[repr(C)]
pub struct Classes {
    /// One entry per vtable seen, in first-seen order.
    pub cache: Cell<[ClassCache; CLASS_CACHE]>,
    /// Entries used.
    pub count: Cell<u32>,
}

/// The finds and observers tests and neighbours set (NULL by default).
#[repr(C)]
pub struct Hooks {
    /// Every item of a capture with its live object (world_hash_member_note; the motion watch).
    pub member_note: Cell<ItemNote>,
    /// Every item once its hashes are final (world_hash_after_item; the hybrid census).
    pub after_item: Cell<ItemNote>,
    /// The open capture's raw find (world_hash_find_raw).
    pub find_raw: Cell<FindFn>,
    /// The health and controller rows' find; NULL: X4's (world_health_find; tests).
    pub health_find: Cell<FindFn>,
}

/// The open capture (C: the world_capture_* statics).
#[repr(C)]
pub struct Capture {
    /// The open capture's find: world_hash_find_live over find_raw (world_capture_find).
    pub find: Cell<FindFn>,
    /// Rows of the open capture (world_capture_total).
    pub total: Cell<u32>,
    /// The next row to read (world_capture_next).
    pub next: Cell<u32>,
    /// The next watch to fill (world_capture_watch).
    pub watch: Cell<u32>,
    /// The tick of the open capture's latest part (world_capture_last).
    pub last_tick: Cell<u64>,
    /// A capture is open (world_capture_is_open).
    pub is_open: Cell<i32>,
    /// The capture part's camera anchor; NULL: none (world_view_anchor).
    pub view_anchor: Cell<Address>,
    /// Rows read absent as the camera anchor's (world_view_left).
    pub view_left: Cell<u64>,
    /// The bank phase before the part's rows (world_banks_before).
    pub banks_before: Cell<BankPhase>,
    /// The bank phase after them (world_banks_after).
    pub banks_after: Cell<BankPhase>,
}

/// The spread census (C: the world_spread_* statics).
#[repr(C)]
pub struct Spread {
    /// Cycles dropped by a full capture or a new cycle (world_spread_cancels).
    pub cancels: Cell<u64>,
    /// The open cycle's first tick (world_spread_first).
    pub first: Cell<u64>,
    /// The open cycle's publish tick (world_spread_publish).
    pub publish: Cell<u64>,
    /// Cycles published (world_spread_cycles).
    pub cycles: Cell<u64>,
    /// Cycles published before their publish tick (world_spread_early).
    pub early: Cell<u64>,
    /// Parts read (world_spread_parts).
    pub parts: Cell<u64>,
    /// The last part's time in microseconds (world_spread_part_us).
    pub part_us: Cell<u64>,
    /// The longest part (world_spread_part_max_us).
    pub part_max_us: Cell<u64>,
    /// The longest cycle (world_spread_cycle_max_us).
    pub cycle_max_us: Cell<u64>,
    /// The open cycle's parts so far (world_spread_sum_us).
    pub sum_us: Cell<u64>,
    /// The last published cycle (world_spread_cycle_us).
    pub cycle_us: Cell<u64>,
}

/// Everything the census keeps between calls.
#[repr(C, align(16))]
pub struct State {
    /// The watched objects, sorted by saved key (world_hash_watches; roots.h fills their inputs).
    pub watches: Cell<[Watch; WATCH_MAX]>,
    /// Watches used (world_hash_watch_count).
    pub watch_count: Cell<u32>,
    /// Counters and the published capture.
    pub census: Census,
    /// The class cache.
    pub classes: Classes,
    /// Finds and observers.
    pub hooks: Hooks,
    /// The open capture.
    pub capture: Capture,
    /// The spread census.
    pub spread: Spread,
}

/// The one census state.
pub static STATE: State = State {
    watches: Cell::new([Watch::EMPTY; WATCH_MAX]),
    watch_count: Cell::new(0),
    census: Census {
        count: Cell::new(0),
        created_count: Cell::new(0),
        changes: Cell::new(0),
        alive: Cell::new(0),
        class_unknown: Cell::new(0),
        motion_unknown: Cell::new(0),
        parent_unknown: Cell::new(0),
        tick: Cell::new(0),
        scans: Cell::new(0),
        failures: Cell::new(0),
        failure_id: Cell::new(0),
        schema: Cell::new(1),
        stage: Cell::new(CText::of(c"not_started")),
        dead_zones: Cell::new(0),
        dead_skipped: Cell::new(0),
    },
    classes: Classes {
        cache: Cell::new([ClassCache { vtable: 0, flags: 0 }; CLASS_CACHE]),
        count: Cell::new(0),
    },
    hooks: Hooks {
        member_note: Cell::new(None),
        after_item: Cell::new(None),
        find_raw: Cell::new(None),
        health_find: Cell::new(None),
    },
    capture: Capture {
        find: Cell::new(None),
        total: Cell::new(0),
        next: Cell::new(0),
        watch: Cell::new(0),
        last_tick: Cell::new(0),
        is_open: Cell::new(0),
        view_anchor: Cell::new(Address::NULL),
        view_left: Cell::new(0),
        banks_before: Cell::new(super::types::BankPhase::ZERO),
        banks_after: Cell::new(super::types::BankPhase::ZERO),
    },
    spread: Spread {
        cancels: Cell::new(0),
        first: Cell::new(0),
        publish: Cell::new(0),
        cycles: Cell::new(0),
        early: Cell::new(0),
        parts: Cell::new(0),
        part_us: Cell::new(0),
        part_max_us: Cell::new(0),
        cycle_max_us: Cell::new(0),
        sum_us: Cell::new(0),
        cycle_us: Cell::new(0),
    },
};

/// Set the stage text (C: world_hash_stage = "...").
pub fn stage(text: &'static core::ffi::CStr) {
    STATE.census.stage.set(CText::of(text));
}
