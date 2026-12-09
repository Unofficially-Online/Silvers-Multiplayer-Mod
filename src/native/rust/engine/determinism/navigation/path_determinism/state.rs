//! What path determinism keeps. Armed on the UI thread; the walk, the stamping and the budget run on MoveWorker;
//! nav_refresh_watch reads the published set on any thread. Two statics: the small state, and the big tables kept
//! all zero so they stay in .bss (a single State with nonzero fields would put 15 MB into the DLL's data).
use x4::{Address, AtomicI32, AtomicI64, AtomicU32, CText, Cell, Flag};

use super::c_api::{CursorAfter, SlotTest};
use super::types::{CAPACITY, Item, Member};

/// The switches the Lua methods set (UI thread) and MoveWorker reads.
pub struct Switches {
    /// Armed (the walk's mask accepted): Interlocked.
    pub armed: AtomicI32,
    /// The accepted mask.
    pub mask: Cell<u32>,
    /// native_gate_nav_walk_stamp on: a current controller gets the walk's stamp.
    pub restamp: AtomicI32,
    /// native_gate_path_det_fast: 1 on, 2 check.
    pub fast: AtomicI32,
    /// The diagnostic's batched split on: publish the walk's controllers.
    pub set_on: AtomicI32,
}

/// The walk over the batches (MoveWorker): its thread, and the previous walk's members it compares with.
pub struct Walk {
    /// The walk's thread (0 before the first walk).
    pub thread: AtomicU32,
    /// Inside the walk now.
    pub inside: AtomicI32,
    /// Members of the previous walk.
    pub members: Cell<u32>,
    /// The previous walk is valid.
    pub valid: Flag,
    /// The manager of the previous walk.
    pub manager: Cell<Address>,
    /// The batches as walked (list order, sizes, cursor positions by saved ID).
    pub hash: Cell<u64>,
    /// Players' controllers in the last walk.
    pub players: Cell<u32>,
    /// path_stamp.h's cursor the pass leaves in a batch (NULL: the batch's own).
    pub cursor_after: Cell<CursorAfter>,
}

/// The members' portable keys: the identity tables last seen and the lookup counters (MoveWorker).
pub struct Keys {
    /// The identity tables' generation.
    pub generation: Cell<u32>,
    /// The identity table seen last.
    pub id_table: Cell<Address>,
    /// The identity count seen last (-1: none).
    pub id_count: Cell<i64>,
    /// The created generation seen last.
    pub id_created: Cell<u64>,
    /// Key lookups.
    pub lookups: Cell<u64>,
    /// Keys reused from the cache.
    pub hits: Cell<u64>,
    /// Members asked the created table alone.
    pub created_only: Cell<u64>,
    /// Created-only answers checked against the full lookup.
    pub checked: Cell<u64>,
    /// Of those, the ones that differed.
    pub mismatches: Cell<u64>,
    /// Admitted members without a portable key (summed).
    pub unmapped: Cell<u64>,
    /// Admitted members with a created key (summed).
    pub created: Cell<u64>,
}

/// The cached stamping order (MoveWorker).
pub struct Order {
    /// Items of the cached sorted list.
    pub count: Cell<u32>,
    /// The sorted item list is valid.
    pub valid: Flag,
    /// Walks whose sorted list was reused.
    pub reuses: Cell<u64>,
    /// Walks that rebuilt the sorted list.
    pub rebuilds: Cell<u64>,
}

/// What the stamping frames did (MoveWorker).
pub struct Stamping {
    /// Stamping frames run.
    pub frames: Cell<u64>,
    /// Controllers the walk refreshed onto the step's time.
    pub stamped: Cell<u64>,
    /// Controllers already current before the walk.
    pub current: Cell<u64>,
    /// Controllers neither.
    pub stale: Cell<u64>,
    /// Members the walk did not admit.
    pub skipped: Cell<u64>,
    /// Controllers restamped.
    pub restamped: Cell<u64>,
    /// The last frame's order hash.
    pub order_hash: Cell<u64>,
    /// The last frame's stamp hash.
    pub stamp_hash: Cell<u64>,
    /// The last frame's game time (the double's bits).
    pub last_time: Cell<u64>,
    /// Controllers of the last stamping frame.
    pub last_count: Cell<u32>,
    /// The read bank of the last stamping frame (none yet at first).
    pub last_bank: Cell<u32>,
    /// Players' controllers in the last stamping frame.
    pub players_last: Cell<u32>,
    /// Players' controllers summed over the stamping frames.
    pub players_total: Cell<u64>,
    /// Frames refreshed through the hold's trampoline.
    pub direct: Cell<u64>,
    /// Frames that could have (check mode).
    pub direct_would: Cell<u64>,
    /// A hold phase opened during a direct walk.
    pub scope_changed: Cell<u64>,
}

/// The pass's clock budget (MoveWorker lifts it, the stop puts it back).
pub struct Budget {
    /// The manager whose budget word we lifted.
    pub manager: Cell<Address>,
    /// The budget is lifted.
    pub applied: Flag,
    /// The budget was put back at the stop.
    pub restored: Flag,
    /// Budget frames verified.
    pub frames: Cell<u64>,
}

/// The early-read test: client 1 refreshes the first controllers one ulp later (tests and Lua set it).
pub struct Early {
    /// Every N ticks.
    pub every: Cell<u32>,
    /// The first K controllers.
    pub count: Cell<u32>,
    /// Early reads made.
    pub calls: Cell<u64>,
    /// Early reads that moved the cursor.
    pub refreshed: Cell<u64>,
    /// A test's stand-in for the client slot (NULL: stats.slot).
    pub slot_test: Cell<SlotTest>,
}

/// Which of the two controller sets is published, and their counts (readers on any thread).
pub struct Published {
    /// Which of the two sets is published.
    pub index: AtomicI32,
    /// Each set's count.
    pub count: [AtomicI32; 2],
}

/// The last frame's microseconds (status).
pub struct Timings {
    /// The walk's microseconds.
    pub collect_us: Cell<u64>,
    /// The sort's microseconds.
    pub sort_us: Cell<u64>,
    /// The refreshes' microseconds.
    pub refresh_us: Cell<u64>,
    /// The frame's microseconds.
    pub total_us: Cell<u64>,
    /// The longest frame.
    pub max_total_us: Cell<u64>,
}

/// The small state (C's statics other than the tables), by concern.
#[repr(C, align(16))]
pub struct State {
    /// The switches.
    pub switches: Switches,
    /// The walk.
    pub walk: Walk,
    /// The portable keys.
    pub keys: Keys,
    /// The cached stamping order.
    pub order: Order,
    /// The stamping frames.
    pub stamping: Stamping,
    /// The pass's clock budget.
    pub budget: Budget,
    /// The early-read test.
    pub early: Early,
    /// The published controller sets.
    pub published: Published,
    /// The timings.
    pub timings: Timings,
    /// Failures (gate.c reads).
    pub failures: AtomicI64,
    /// The last step reached (a literal).
    pub stage: Cell<CText>,
}

/// The big tables, all zero at start (C's static arrays; MoveWorker writes, the watch reads the sets).
#[repr(C, align(16))]
pub struct Tables {
    /// The stamping order.
    pub items: Cell<[Item; CAPACITY]>,
    /// The radix sort's other buffer.
    pub sort_tmp: Cell<[Item; CAPACITY]>,
    /// The two published controller sets (sorted addresses).
    pub set: Cell<[[Address; CAPACITY]; 2]>,
    /// The previous walk's members.
    pub seq: Cell<[Member; CAPACITY]>,
    /// The radix sort's byte counts (C's static local).
    pub counts: Cell<[[u32; 256]; 9]>,
}

/// The small state.
pub static STATE: State = State {
    switches: Switches {
        armed: AtomicI32::new(0),
        mask: Cell::new(0),
        restamp: AtomicI32::new(0),
        fast: AtomicI32::new(0),
        set_on: AtomicI32::new(0),
    },
    walk: Walk {
        thread: AtomicU32::new(0),
        inside: AtomicI32::new(0),
        members: Cell::new(0),
        valid: Flag::new(false),
        manager: Cell::new(Address::NULL),
        hash: Cell::new(0),
        players: Cell::new(0),
        cursor_after: Cell::new(None),
    },
    keys: Keys {
        generation: Cell::new(1),
        id_table: Cell::new(Address::NULL),
        id_count: Cell::new(-1),
        id_created: Cell::new(0),
        lookups: Cell::new(0),
        hits: Cell::new(0),
        created_only: Cell::new(0),
        checked: Cell::new(0),
        mismatches: Cell::new(0),
        unmapped: Cell::new(0),
        created: Cell::new(0),
    },
    order: Order {
        count: Cell::new(0),
        valid: Flag::new(false),
        reuses: Cell::new(0),
        rebuilds: Cell::new(0),
    },
    stamping: Stamping {
        frames: Cell::new(0),
        stamped: Cell::new(0),
        current: Cell::new(0),
        stale: Cell::new(0),
        skipped: Cell::new(0),
        restamped: Cell::new(0),
        order_hash: Cell::new(0),
        stamp_hash: Cell::new(0),
        last_time: Cell::new(0),
        last_count: Cell::new(0),
        last_bank: Cell::new(x4::data::navigation_controller::proposed::REFRESHED_BANK_NONE),
        players_last: Cell::new(0),
        players_total: Cell::new(0),
        direct: Cell::new(0),
        direct_would: Cell::new(0),
        scope_changed: Cell::new(0),
    },
    budget: Budget {
        manager: Cell::new(Address::NULL),
        applied: Flag::new(false),
        restored: Flag::new(false),
        frames: Cell::new(0),
    },
    early: Early {
        every: Cell::new(0),
        count: Cell::new(0),
        calls: Cell::new(0),
        refreshed: Cell::new(0),
        slot_test: Cell::new(None),
    },
    published: Published { index: AtomicI32::new(0), count: [AtomicI32::new(0), AtomicI32::new(0)] },
    timings: Timings {
        collect_us: Cell::new(0),
        sort_us: Cell::new(0),
        refresh_us: Cell::new(0),
        total_us: Cell::new(0),
        max_total_us: Cell::new(0),
    },
    failures: AtomicI64::new(0),
    stage: Cell::new(CText::of(c"idle")),
};

/// The big tables.
pub static TABLES: Tables = Tables {
    items: Cell::new([Item::ZERO; CAPACITY]),
    sort_tmp: Cell::new([Item::ZERO; CAPACITY]),
    set: Cell::new([[Address::NULL; CAPACITY]; 2]),
    seq: Cell::new([Member::ZERO; CAPACITY]),
    counts: Cell::new([[0; 256]; 9]),
};

/// Set the stage text (C's `path_det_stage = "..."`).
pub fn stage(text: &'static core::ffi::CStr) {
    STATE.stage.set(CText::of(text));
}
