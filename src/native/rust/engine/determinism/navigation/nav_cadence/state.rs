//! What Nav cadence keeps. The install and the switches are written by the UI thread before the first frame and by
//! the main thread at the stop; the counts, the deadline tables and the rows by the thread that runs the
//! navigation upkeep (the UI thread); failures from any thread (interlocked). C-named fields are test-visible.
use x4::data::navigation_controller;
use x4::{AtomicI32, AtomicI64, Cell, Ordering};

use x4::CText;

use super::types::{ACTOR_CAPACITY, Counts, PROBE_TABLE, RING, RingRow, SITES, ShipState, SiteRow, WATCH};

/// The install, the counts, the deadline tables and the rows (C's nav_cadence.h statics).
#[repr(C, align(16))]
pub struct State {
    /// The four branch sites and their values (C's const table).
    pub sites: Cell<[SiteRow; SITES]>,
    /// The armed mode (types::mode).
    pub mode: Cell<i32>,
    /// 1 once armed.
    pub installed: Cell<i32>,
    /// 1 when the restore took everything back.
    pub restored: Cell<i32>,
    /// 1 while sites hold our branches.
    pub patched: Cell<i32>,
    /// 1 while the upkeep calls are counted (interlocked; C's volatile LONG).
    pub active: AtomicI32,
    /// This frame's counts per group (0 fixture, 1 other).
    pub frame: Cell<[Counts; 2]>,
    /// The session's counts per group.
    pub total: Cell<[Counts; 2]>,
    /// The tick `frame` holds (u64::MAX before the first call).
    pub tick: Cell<u64>,
    /// The first tick with a refresh due at once.
    pub first_now: Cell<u64>,
    /// The first tick with a refresh due within a second.
    pub first_mid: Cell<u64>,
    /// Upkeep calls whose controller could not be read.
    pub unreadable: Cell<u64>,
    /// Failures (interlocked): a full ID table, a changed site, the nav module gone.
    pub failures: AtomicI64,
    /// Where the arm or the check stopped, or "armed" (a static C text).
    pub stage: Cell<CText>,
    /// The obstacle-probe deadlines (native_gate_nav_probe_init).
    pub probe: Deadlines,
    /// The parameter refresh deadlines (native_gate_nav_params_init).
    pub params: Deadlines,
    /// The state rows of fixture and watched ships.
    pub rows: RowState,
}

/// One kind of loaded deadline re-based to "due now" (C's nav_probe_* / nav_params_* statics).
#[repr(C)]
pub struct Deadlines {
    /// Insert-only table of the portable IDs seen (0 free).
    pub table: Cell<[u64; PROBE_TABLE]>,
    /// IDs in the table.
    pub count: Cell<u32>,
    /// 1 once armed.
    pub armed: Cell<i32>,
    /// Deadlines pinned while the block was off.
    pub pins: Cell<u64>,
    /// Deadlines set at an ID's first call.
    pub inits: Cell<u64>,
    /// Calls whose ship had no portable ID.
    pub unmapped: Cell<u64>,
    /// Ships created in an admitted frame, left alone (params only).
    pub created: Cell<u64>,
    /// The first tick with an init.
    pub first: Cell<u64>,
    /// The tick the frame counts hold (u64::MAX before the first call).
    pub tick: Cell<u64>,
    /// Pins in that tick.
    pub frame_pins: Cell<u64>,
    /// Inits in that tick.
    pub frame_inits: Cell<u64>,
}

impl Deadlines {
    /// The zeroed statics (tick u64::MAX).
    const fn new() -> Self {
        Self {
            table: Cell::new([0; PROBE_TABLE]),
            count: Cell::new(0),
            armed: Cell::new(0),
            pins: Cell::new(0),
            inits: Cell::new(0),
            unmapped: Cell::new(0),
            created: Cell::new(0),
            first: Cell::new(0),
            tick: Cell::new(u64::MAX),
            frame_pins: Cell::new(0),
            frame_inits: Cell::new(0),
        }
    }
}

/// The state rows (C's nav_cadence_last ... nav_cadence_rows).
#[repr(C)]
pub struct RowState {
    /// Each fixture actor's last state, by slot (actor - 1).
    pub last: Cell<[ShipState; ACTOR_CAPACITY]>,
    /// Each watched ship's last state.
    pub watch_last: Cell<[ShipState; WATCH]>,
    /// 1 once a fixture actor has a row.
    pub seen: Cell<[u8; ACTOR_CAPACITY]>,
    /// 1 once a watched ship has a row.
    pub watch_seen: Cell<[u8; WATCH]>,
    /// The saved IDs of watched non-fixture ships.
    pub watch_ids: Cell<[u64; WATCH]>,
    /// Watched ships.
    pub watch_count: Cell<u32>,
    /// The ring.
    pub ring: Cell<[RingRow; RING]>,
    /// Rows written (interlocked; the next row's index).
    pub count: AtomicI64,
}

/// One branch site's row of the table (C's initializer).
const fn site(rva: u32, original: u16, distant: u16, every: u16) -> SiteRow {
    SiteRow { rva, original, distant, every, pad: 0 }
}

/// The one Nav cadence state.
pub static STATE: State = State {
    sites: Cell::new([
        // jae near-or-draw: 'far' jmp, 'every' a 2-byte nop.
        site(navigation_controller::site::PARAMS_NEAR_OR_DRAW.rva, 0x0573, 0x05eb, 0x9066),
        // jae far: 'far' jmp, 'every' untouched.
        site(navigation_controller::proposed::site::PARAMS_FAR.rva, 0x1473, 0x14eb, 0x1473),
        // jb near: 'far' a 2-byte nop, 'every' jmp.
        site(navigation_controller::site::PROBE_NEAR.rva, 0x4272, 0x9066, 0x42eb),
        // jae far: 'far' jmp, 'every' untouched.
        site(navigation_controller::site::PROBE_FAR.rva, 0x1773, 0x17eb, 0x1773),
    ]),
    mode: Cell::new(0),
    installed: Cell::new(0),
    restored: Cell::new(0),
    patched: Cell::new(0),
    active: AtomicI32::new(0),
    frame: Cell::new([Counts::ZERO; 2]),
    total: Cell::new([Counts::ZERO; 2]),
    tick: Cell::new(u64::MAX),
    first_now: Cell::new(0),
    first_mid: Cell::new(0),
    unreadable: Cell::new(0),
    failures: AtomicI64::new(0),
    stage: Cell::new(CText::of(c"idle")),
    probe: Deadlines::new(),
    params: Deadlines::new(),
    rows: RowState {
        last: Cell::new([ShipState::ZERO; ACTOR_CAPACITY]),
        watch_last: Cell::new([ShipState::ZERO; WATCH]),
        seen: Cell::new([0; ACTOR_CAPACITY]),
        watch_seen: Cell::new([0; WATCH]),
        watch_ids: Cell::new([0; WATCH]),
        watch_count: Cell::new(0),
        ring: Cell::new([RingRow::ZERO; RING]),
        count: AtomicI64::new(0),
    },
};

/// A failure: its stage and the interlocked count.
pub fn fail(stage: CText) {
    STATE.stage.set(stage);
    STATE.failures.fetch_add(1, Ordering::SeqCst);
}
