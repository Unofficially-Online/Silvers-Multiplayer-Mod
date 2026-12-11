//! The census's own state (C: the statics of session/world_hash/items.h, row.h, capture.h): one cell per C
//! variable. The kept C part (roots.h, table.h, record.h) reads and writes most of it under its C names; every
//! cell is written on the UI thread at a step boundary, except where a field says otherwise.
use x4::c::c_char;
use x4::crt::CBlock;
use x4::crypto::{Sha256Algorithm, Sha256Hash};
use x4::thread::Handle;
use x4::{Address, AtomicI32, CText, Cell, RunTable};

use super::c_api::{FindFn, ItemNote, PINS, ReaderFn, SinkFn, sample_reader};
use super::types::{
    BankPhase, CLASS_CACHE, ClassCache, DOMAINS, Item, Job, NAV_PINS, PATH_UNITS, Pin, STATE_BYTES,
    STATIC_TICKS, SUMMARY_BYTES, WATCH_MAX, Watch,
};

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

/// The item tables, the reader and the last capture's texts (C: the statics of tables.h and table.h).
#[repr(C)]
pub struct Tables {
    /// The saved rows, sorted by saved key (world_hash_items; hash_init allocates, tests may clear).
    pub items: Cell<Option<RunTable<Item>>>,
    /// The created rows, sorted by saved key (world_hash_created).
    pub created: Cell<Option<RunTable<Item>>>,
    /// Table indexes of the rows whose hashes changed in the last capture (world_hash_changed).
    pub changed: Cell<Option<RunTable<u32>>>,
    /// A joiner's gone rows added to the table (world_hash_gone_added).
    pub gone_added: Cell<u32>,
    /// A joiner's gone rows it had itself (world_hash_gone_dupes).
    pub gone_dupes: Cell<u32>,
    /// A joiner's created rows taken from the session's census (world_hash_rows_taken).
    pub rows_taken: Cell<u64>,
    /// Created rows the join save left out, added as absent (world_hash_rows_left_out).
    pub rows_left_out: Cell<u32>,
    /// Every capture read goes through it: the guarded copy unless a test sets another (world_hash_reader).
    pub reader: Cell<ReaderFn>,
    /// The last capture's summary text (world_hash_summary; close writes it).
    pub summary: Cell<[c_char; SUMMARY_BYTES]>,
    /// The last capture's state text (world_hash_state; close writes it).
    pub state_text: Cell<[c_char; STATE_BYTES]>,
}

/// The BCrypt SHA-256 handles (C: world_sha_*).
#[repr(C)]
pub struct Sha {
    /// The algorithm provider (world_sha_algorithm).
    pub algorithm: Cell<Option<Sha256Algorithm>>,
    /// The per-row hash (world_sha_row).
    pub row: Cell<Option<Sha256Hash>>,
    /// One root per domain (world_sha_roots; C sees the first as world_sha_root0 and the four as an array).
    pub roots: [Cell<Option<Sha256Hash>>; DOMAINS],
    /// The nav-only hash (world_sha_nav).
    pub nav: Cell<Option<Sha256Hash>>,
}

/// WORLD_STATIC rows (C: the world_static_* statics of static.h).
#[repr(C)]
pub struct Statics {
    /// The listed ticks (world_static_ticks).
    pub ticks: Cell<[u64; STATIC_TICKS]>,
    /// Ticks listed (world_static_nticks).
    pub tick_count: Cell<u32>,
    /// Where the rows go when a capture completes (world_static_sink).
    pub sink: Cell<SinkFn>,
    /// The rows' text, grown by doubling (world_static_buffer; C heap).
    pub buffer: Cell<Option<CBlock<c_char>>>,
    /// Bytes of text used (world_static_used).
    pub used: Cell<usize>,
    /// Bytes allocated (world_static_capacity).
    pub capacity: Cell<usize>,
    /// This capture writes WORLD_STATIC rows (world_static_now).
    pub now: Cell<i32>,
    /// The tick of the capture being written (world_static_tick).
    pub tick: Cell<u64>,
    /// Rows written (world_static_rows).
    pub rows: Cell<u64>,
    /// Rows that did not fit or find memory (world_static_dropped).
    pub dropped: Cell<u64>,
}

/// The navigation index and the nav-only hash (C: the world_nav_* statics of nav_index.h and nav.h).
#[repr(C)]
pub struct Nav {
    /// Table indexes of the rows with navigation bytes (world_nav_index).
    pub index: Cell<Option<RunTable<u32>>>,
    /// Entries used (world_nav_index_count).
    pub index_count: Cell<u32>,
    /// Entries allocated (world_nav_index_capacity).
    pub index_capacity: Cell<u32>,
    /// Nav-only hashes made (world_nav_hashes).
    pub hashes: Cell<u64>,
    /// Rows gone at the last nav-only hash (world_nav_gone).
    pub gone: Cell<u64>,
    /// Rows with another controller at the last nav-only hash (world_nav_moved).
    pub moved: Cell<u64>,
    /// The last nav-only hash's time in microseconds (world_nav_last_us).
    pub last_us: Cell<u64>,
    /// The longest nav-only hash (world_nav_max_us).
    pub max_us: Cell<u64>,
    /// The last check the nav-only hash reached (world_nav_stage).
    pub stage: Cell<CText>,
    /// The index a capture builds as it reads (world_nav_build).
    pub build: Cell<Option<RunTable<u32>>>,
    /// Entries used (world_nav_build_count).
    pub build_count: Cell<u32>,
    /// Entries allocated (world_nav_build_capacity).
    pub build_capacity: Cell<u32>,
    /// The build buffer may be published (world_nav_build_ok).
    pub build_ok: Cell<i32>,
    /// The navigation code pins (world_nav_pins).
    pub pins: Cell<[Pin; NAV_PINS]>,
}

/// The record files and their writer thread (C: the world_record_* statics of record.h).
#[repr(C)]
pub struct Record {
    /// The files' path prefix, UTF-16 (world_record_prefix).
    pub prefix: Cell<[u16; PATH_UNITS]>,
    /// Files kept (world_record_keep; 0 not armed).
    pub keep: Cell<u32>,
    /// Characters of the prefix (world_record_prefix_length).
    pub prefix_length: Cell<u32>,
    /// Records handed to the writer (world_record_writes).
    pub writes: Cell<u64>,
    /// Records that failed (world_record_failures).
    pub failures: Cell<u64>,
    /// Rows of the last record (world_record_last_rows).
    pub last_rows: Cell<u64>,
    /// Bytes of the last record (world_record_last_bytes).
    pub last_bytes: Cell<u64>,
    /// Microseconds the last hand-over took (world_record_last_us).
    pub last_us: Cell<u64>,
    /// The longest hand-over (world_record_max_us).
    pub max_us: Cell<u64>,
    /// Where the record stands (world_record_stage).
    pub stage: Cell<CText>,
    /// 1: the next record is whole (world_record_full_next; Interlocked, the join sets it).
    pub full_next: AtomicI32,
    /// Whole records written (world_record_full_writes).
    pub full_writes: Cell<u64>,
    /// The record being written (world_record_job).
    pub job: Job,
    /// The writer thread of that job, none when settled (world_record_thread).
    pub thread: Cell<Option<Handle>>,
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
    /// The item tables and texts.
    pub tables: Tables,
    /// The SHA-256 handles.
    pub sha: Sha,
    /// WORLD_STATIC rows.
    pub statics: Statics,
    /// The navigation index and nav-only hash.
    pub nav: Nav,
    /// The record files.
    pub record: Record,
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
    tables: Tables {
        items: Cell::new(None),
        created: Cell::new(None),
        changed: Cell::new(None),
        gone_added: Cell::new(0),
        gone_dupes: Cell::new(0),
        rows_taken: Cell::new(0),
        rows_left_out: Cell::new(0),
        reader: Cell::new(Some(sample_reader)),
        summary: Cell::new([0; SUMMARY_BYTES]),
        state_text: Cell::new([0; STATE_BYTES]),
    },
    sha: Sha {
        algorithm: Cell::new(None),
        row: Cell::new(None),
        roots: [const { Cell::new(None) }; DOMAINS],
        nav: Cell::new(None),
    },
    statics: Statics {
        ticks: Cell::new([0; STATIC_TICKS]),
        tick_count: Cell::new(0),
        sink: Cell::new(None),
        buffer: Cell::new(None),
        used: Cell::new(0),
        capacity: Cell::new(0),
        now: Cell::new(0),
        tick: Cell::new(0),
        rows: Cell::new(0),
        dropped: Cell::new(0),
    },
    nav: Nav {
        index: Cell::new(None),
        index_count: Cell::new(0),
        index_capacity: Cell::new(0),
        hashes: Cell::new(0),
        gone: Cell::new(0),
        moved: Cell::new(0),
        last_us: Cell::new(0),
        max_us: Cell::new(0),
        stage: Cell::new(CText::of(c"idle")),
        build: Cell::new(None),
        build_count: Cell::new(0),
        build_capacity: Cell::new(0),
        build_ok: Cell::new(0),
        pins: Cell::new(PINS),
    },
    record: Record {
        prefix: Cell::new([0; PATH_UNITS]),
        keep: Cell::new(0),
        prefix_length: Cell::new(0),
        writes: Cell::new(0),
        failures: Cell::new(0),
        last_rows: Cell::new(0),
        last_bytes: Cell::new(0),
        last_us: Cell::new(0),
        max_us: Cell::new(0),
        stage: Cell::new(CText::of(c"off")),
        full_next: AtomicI32::new(0),
        full_writes: Cell::new(0),
        job: Job {
            buffer: Cell::new(None),
            head: Cell::new(0),
            length: Cell::new(0),
            rows: Cell::new(0),
            full: Cell::new(0),
            path: Cell::new([0; PATH_UNITS]),
            kpath: Cell::new([0; PATH_UNITS]),
            ok: AtomicI32::new(0),
        },
        thread: Cell::new(None),
    },
};

/// Set the stage text (C: world_hash_stage = "...").
pub fn stage(text: &'static core::ffi::CStr) {
    STATE.census.stage.set(CText::of(text));
}

/// Set the nav-only hash's stage text (C: world_nav_stage = "...").
pub fn nav_stage(text: &'static core::ffi::CStr) {
    STATE.nav.stage.set(CText::of(text));
}
