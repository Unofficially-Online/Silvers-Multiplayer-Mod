//! The module's state: the C module's statics, same names, same C types, so the C unit (the gate, its other
//! modules and the gate tests) reads and writes them as before (determinism/attention/view_points/rust.h declares them extern).
//!
//! Owners: the frame thread (the MoveWorker, `ui_thread`) arms and latches; every evaluation runs under view_lock
//! (X4 calls view_attention from the MoveWorker and, while loading, from other threads); counters marked
//! "any thread" are atomics as in C.
#![allow(unsafe_code)] // #[unsafe(no_mangle)] only: the C names of the statics
#![allow(non_upper_case_globals)]

use core::ffi::{c_char, c_int, c_void};
use core::ptr::null_mut;
use core::sync::atomic::{AtomicI32, AtomicI64};

use x4::Global;
use x4::global::Member;
use x4::global::Table;
use x4::sync::Lock;

pub const VIEW_SITES: usize = 20;
pub const VIEW_MAX: usize = 8;
pub const VIEW_LEVELS: usize = 12;
pub const VIEW_EXTRA_MAX: usize = 16;
pub const VIEW_EXTRA_STOPS: usize = 8;
pub const VIEW_ROW_RING: usize = 8192;
pub const VIEW_ROW_CHAIN: usize = 4;
pub const VIEW_ROW_SEEN: usize = 262_144;
pub const VIEW_TRIGGERS: usize = 9;
pub const VIEW_UI_SCOPES: usize = 7;
pub const VIEW_CALLERS: usize = 24;
/// One view point per pilot slot; every slot by default.
pub const PILOT_SLOTS: u32 = 8;
pub const VIEW_MASK_ALL: u32 = (1 << PILOT_SLOTS) - 1;

pub const VIEW_OFF: c_int = 0;
pub const VIEW_PLAYERS: c_int = 1;
pub const VIEW_OBSERVE: c_int = 2;
pub const VIEW_TRIGGER_OFF: c_int = 0;
pub const VIEW_TRIGGER_BLOCK: c_int = 1;
pub const VIEW_TRIGGER_OBSERVE: c_int = 2;
pub const VIEW_UI_OFF: c_int = 0;
pub const VIEW_UI_BLOCK: c_int = 1;
pub const VIEW_UI_OBSERVE: c_int = 2;
pub const VIEW_UI_NONE: u32 = 0;
pub const VIEW_UI_PRESENT: u32 = 1;
pub const VIEW_UI_VIEW: u32 = 2;
pub const VIEW_UI_DISPATCH: u32 = 3;
pub const VIEW_UI_RENDER: u32 = 4;
pub const VIEW_UI_SLOT6: u32 = 5;
pub const VIEW_UI_CAMERA: u32 = 6;
pub const VIEW_SOURCE_PLAYER: c_int = 0;
pub const VIEW_SOURCE_SHIP: c_int = 1;

pub type SetAttentionOverride = Option<extern "C" fn(*mut c_void, c_int)>;
pub type BeforeRefresh = Option<extern "C" fn(u64)>;
pub type RefreshHold = Option<extern "C" fn() -> c_int>;
pub type AfterConnect = Option<extern "C" fn(*mut c_void)>;
pub type UiStackOverride = Option<extern "C" fn(*mut u32, u32) -> u32>;
pub type ExtraLookup = Option<extern "C" fn(u64, *mut u64) -> *mut c_void>;

/// view_row_t
#[repr(C)]
#[derive(Clone, Copy)]
pub struct ViewRow {
    pub tick: u64,
    pub key: u64,
    pub vtable: u32,
    pub trigger: u32,
    pub chain: [u32; VIEW_ROW_CHAIN],
    pub level: c_int,
    pub camera: c_int,
    pub klass: u8,
}
impl ViewRow {
    pub const ZERO: Self =
        Self { tick: 0, key: 0, vtable: 0, trigger: 0, chain: [0; 4], level: 0, camera: 0, klass: 0 };
}

/// The rows' change table: an object's last (level, camera).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct RowSeen {
    pub object: *const c_void,
    pub level: c_int,
    pub camera: c_int,
}
impl RowSeen {
    pub const ZERO: Self = Self { object: core::ptr::null(), level: 0, camera: 0 };
}

/// An evaluation caller pair and its count.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Caller {
    pub trigger: u32,
    pub caller: u32,
    pub count: u64,
}

/// view_extra_route_t
#[repr(C)]
#[derive(Clone, Copy)]
pub struct ExtraRoute {
    pub saved: [u64; VIEW_EXTRA_STOPS],
    pub runtime: [u64; VIEW_EXTRA_STOPS],
    pub stops: u32,
}
impl ExtraRoute {
    pub const ZERO: Self = Self { saved: [0; VIEW_EXTRA_STOPS], runtime: [0; VIEW_EXTRA_STOPS], stops: 0 };
}

macro_rules! global {
    ($($name:ident : $t:ty = $v:expr;)*) => {$(
        #[unsafe(no_mangle)]
        pub static $name: Global<$t> = Global::new($v);
    )*};
}

#[unsafe(no_mangle)]
pub static view_trigger_sites: Table<[u32; VIEW_TRIGGERS]> = Table(x4::data::attention::TRIGGER_RETURNS);

global! {
    // Arming and patches (frame thread).
    view_mode: c_int = 0;
    view_installed: c_int = 0;
    view_page: *mut u8 = null_mut();
    view_lock_ready: c_int = 0;
    // The latch (frame thread, under view_lock).
    view_points: [*mut c_void; VIEW_MAX] = [null_mut(); VIEW_MAX];
    view_count: u32 = 0;
    view_latched: u32 = 0;
    view_ids: [u64; VIEW_MAX] = [0; VIEW_MAX];
    view_slots: [u8; VIEW_MAX] = [0; VIEW_MAX];
    view_refresh_holds: u64 = 0;
    view_before_refresh: BeforeRefresh = None;
    view_refresh_hold: RefreshHold = None;
    view_after_connect: AfterConnect = None;
    view_set_attention_override: SetAttentionOverride = None;
    // Evaluation counters (under view_lock).
    view_tick: u64 = u64::MAX;
    view_depth: u32 = 0;
    view_point_floors: u64 = 0;
    // Phantom players (frame thread).
    // Diagnostic rows (under view_lock).
    view_rows_armed: c_int = 0;
    // Trigger and UI filters (armed on the frame thread; counted under view_lock).
    view_trigger_mode: c_int = 0;
    view_trigger_blocked: u64 = 0;
    view_ui_mode: c_int = 0;
    view_ui_stack_override: UiStackOverride = None;
    // Source, mask and presence (frame thread, before the first admitted frame).
}

// Any thread (C: volatile LONG / LONG64 with Interlocked*).
#[unsafe(no_mangle)]
pub static view_active: AtomicI32 = AtomicI32::new(0);
#[unsafe(no_mangle)]
pub static view_failures: AtomicI64 = AtomicI64::new(0);
/// The one lock of every evaluation and the latch (recursive).
#[unsafe(no_mangle)]
pub static view_lock: Lock = Lock::new();

// ---- The module's own state, one struct per concern (types.h: struct view_points_<concern>) ----

/// struct view_points_arming: Arming (view_points.h). Written on the gate's thread by arm and restore; foreign by any thread.
#[repr(C, align(16))]
pub struct Arming {
    pub patched: Member<c_int>,
    pub restored: Member<c_int>,
    pub stage: Member<*const c_char>,
    pub foreign: AtomicI64,
}
#[unsafe(no_mangle)]
pub static view_points_arming: Arming = Arming {
    patched: Member::new(0),
    restored: Member::new(0),
    stage: Member::new(c"idle".as_ptr()),
    foreign: AtomicI64::new(0),
};
pub static view_patched: &Member<c_int> = &view_points_arming.patched;
pub static view_restored: &Member<c_int> = &view_points_arming.restored;
pub static view_stage: &Member<*const c_char> = &view_points_arming.stage;
pub static view_foreign: &AtomicI64 = &view_points_arming.foreign;

/// struct view_points_latched: The rest of the latched set and the set before it. Written by the latch under view_lock.
#[repr(C, align(16))]
pub struct Latched {
    pub previous: Member<[*mut c_void; VIEW_MAX]>,
    pub previous_zone: Member<[*mut c_void; VIEW_MAX]>,
    pub previous_zone_id: Member<[u64; VIEW_MAX]>,
    pub previous_count: Member<u32>,
    pub source: Member<u32>,
    pub suits: Member<u32>,
    pub previous_ids: Member<[u64; VIEW_MAX]>,
}
#[unsafe(no_mangle)]
pub static view_points_latched: Latched = Latched {
    previous: Member::new([null_mut(); VIEW_MAX]),
    previous_zone: Member::new([null_mut(); VIEW_MAX]),
    previous_zone_id: Member::new([0; VIEW_MAX]),
    previous_count: Member::new(0),
    source: Member::new(0),
    suits: Member::new(0),
    previous_ids: Member::new([0; VIEW_MAX]),
};
pub static view_previous: &Member<[*mut c_void; VIEW_MAX]> = &view_points_latched.previous;
pub static view_previous_zone: &Member<[*mut c_void; VIEW_MAX]> = &view_points_latched.previous_zone;
pub static view_previous_zone_id: &Member<[u64; VIEW_MAX]> = &view_points_latched.previous_zone_id;
pub static view_previous_count: &Member<u32> = &view_points_latched.previous_count;
pub static view_source: &Member<u32> = &view_points_latched.source;
pub static view_suits: &Member<u32> = &view_points_latched.suits;
pub static view_previous_ids: &Member<[u64; VIEW_MAX]> = &view_points_latched.previous_ids;

/// struct view_points_phantom_set: Phantom players' ships at the last latch. Written by the latch under view_lock.
#[repr(C, align(16))]
pub struct PhantomSet {
    pub points: Member<[*mut c_void; VIEW_EXTRA_MAX]>,
    pub ids: Member<[u64; VIEW_EXTRA_MAX]>,
    pub count: Member<u32>,
}
#[unsafe(no_mangle)]
pub static view_points_phantom_set: PhantomSet = PhantomSet {
    points: Member::new([null_mut(); VIEW_EXTRA_MAX]),
    ids: Member::new([0; VIEW_EXTRA_MAX]),
    count: Member::new(0),
};
pub static view_extra_points: &Member<[*mut c_void; VIEW_EXTRA_MAX]> = &view_points_phantom_set.points;
pub static view_extra_ids: &Member<[u64; VIEW_EXTRA_MAX]> = &view_points_phantom_set.ids;
pub static view_extra_count: &Member<u32> = &view_points_phantom_set.count;

/// struct view_points_counts: Counters of the status row: this step's (frame_*) and the session's. Under view_lock; refreshing by the gate's own refresh on the frame thread.
#[repr(C, align(16))]
pub struct Counts {
    pub frame_calls: Member<u64>,
    pub frame_evaluations: Member<u64>,
    pub frame_differ: Member<u64>,
    pub frame_levels: Member<[u64; VIEW_LEVELS]>,
    pub calls: Member<u64>,
    pub evaluations: Member<u64>,
    pub differ: Member<u64>,
    pub first_differ: Member<u64>,
    pub refreshes: Member<u64>,
    pub latches: Member<u64>,
    pub unreadable: Member<u64>,
    pub refreshing: Member<u32>,
}
#[unsafe(no_mangle)]
pub static view_points_counts: Counts = Counts {
    frame_calls: Member::new(0),
    frame_evaluations: Member::new(0),
    frame_differ: Member::new(0),
    frame_levels: Member::new([0; VIEW_LEVELS]),
    calls: Member::new(0),
    evaluations: Member::new(0),
    differ: Member::new(0),
    first_differ: Member::new(0),
    refreshes: Member::new(0),
    latches: Member::new(0),
    unreadable: Member::new(0),
    refreshing: Member::new(0),
};
pub static view_frame_calls: &Member<u64> = &view_points_counts.frame_calls;
pub static view_frame_evaluations: &Member<u64> = &view_points_counts.frame_evaluations;
pub static view_frame_differ: &Member<u64> = &view_points_counts.frame_differ;
pub static view_frame_levels: &Member<[u64; VIEW_LEVELS]> = &view_points_counts.frame_levels;
pub static view_calls: &Member<u64> = &view_points_counts.calls;
pub static view_evaluations: &Member<u64> = &view_points_counts.evaluations;
pub static view_differ: &Member<u64> = &view_points_counts.differ;
pub static view_first_differ: &Member<u64> = &view_points_counts.first_differ;
pub static view_refreshes: &Member<u64> = &view_points_counts.refreshes;
pub static view_latches: &Member<u64> = &view_points_counts.latches;
pub static view_unreadable: &Member<u64> = &view_points_counts.unreadable;
pub static view_refreshing: &Member<u32> = &view_points_counts.refreshing;

/// struct view_points_sites: Our page's neighbours and the re-parent rule. Written by the arm and the tests; the counts by the rewritten ConnectTo call (interlocked); pin_copy by the C pins (rust.h).
#[repr(C, align(16))]
pub struct Sites {
    pub stub_page: Member<*mut u8>,
    pub connect_on: Member<c_int>,
    pub connect_calls: AtomicI64,
    pub connect_raises: AtomicI64,
    pub pin_copy: Member<[u8; 1280]>,
}
#[unsafe(no_mangle)]
pub static view_points_sites: Sites = Sites {
    stub_page: Member::new(null_mut()),
    connect_on: Member::new(1),
    connect_calls: AtomicI64::new(0),
    connect_raises: AtomicI64::new(0),
    pin_copy: Member::new([0; 1280]),
};
pub static view_stub_page: &Member<*mut u8> = &view_points_sites.stub_page;
pub static view_connect_on: &Member<c_int> = &view_points_sites.connect_on;
pub static view_connect_calls: &AtomicI64 = &view_points_sites.connect_calls;
pub static view_connect_raises: &AtomicI64 = &view_points_sites.connect_raises;

/// struct view_points_rows: Diagnostic rows. Written by evaluations under view_lock.
#[repr(C, align(16))]
pub struct Rows {
    pub ring: Member<[ViewRow; VIEW_ROW_RING]>,
    pub seen: Member<[RowSeen; VIEW_ROW_SEEN]>,
    pub count: AtomicI64,
    pub started: Member<c_int>,
    pub full: Member<u64>,
    pub callers: Member<[Caller; VIEW_CALLERS]>,
    pub caller_count: Member<u32>,
    pub caller_other: Member<u64>,
}
#[unsafe(no_mangle)]
pub static view_points_rows: Rows = Rows {
    ring: Member::new([ViewRow::ZERO; VIEW_ROW_RING]),
    seen: Member::new([RowSeen::ZERO; VIEW_ROW_SEEN]),
    count: AtomicI64::new(0),
    started: Member::new(0),
    full: Member::new(0),
    callers: Member::new([Caller { trigger: 0, caller: 0, count: 0 }; VIEW_CALLERS]),
    caller_count: Member::new(0),
    caller_other: Member::new(0),
};
pub static view_row_ring: &Member<[ViewRow; VIEW_ROW_RING]> = &view_points_rows.ring;
pub static view_row_seen: &Member<[RowSeen; VIEW_ROW_SEEN]> = &view_points_rows.seen;
pub static view_rows: &AtomicI64 = &view_points_rows.count;
pub static view_rows_started: &Member<c_int> = &view_points_rows.started;
pub static view_row_full: &Member<u64> = &view_points_rows.full;
pub static view_callers: &Member<[Caller; VIEW_CALLERS]> = &view_points_rows.callers;
pub static view_caller_count: &Member<u32> = &view_points_rows.caller_count;
pub static view_caller_other: &Member<u64> = &view_points_rows.caller_other;

/// struct view_points_filter_counts: Evaluations kept out, counted. Written by evaluations under view_lock.
#[repr(C, align(16))]
pub struct FilterCounts {
    pub trigger_counts: Member<[u64; VIEW_TRIGGERS]>,
    pub ui_counts: Member<[u64; VIEW_UI_SCOPES]>,
    pub ui_blocked: Member<u64>,
    pub ui_local: Member<u64>,
}
#[unsafe(no_mangle)]
pub static view_points_filter_counts: FilterCounts = FilterCounts {
    trigger_counts: Member::new([0; VIEW_TRIGGERS]),
    ui_counts: Member::new([0; VIEW_UI_SCOPES]),
    ui_blocked: Member::new(0),
    ui_local: Member::new(0),
};
pub static view_trigger_counts: &Member<[u64; VIEW_TRIGGERS]> = &view_points_filter_counts.trigger_counts;
pub static view_ui_counts: &Member<[u64; VIEW_UI_SCOPES]> = &view_points_filter_counts.ui_counts;
pub static view_ui_blocked: &Member<u64> = &view_points_filter_counts.ui_blocked;
pub static view_ui_local: &Member<u64> = &view_points_filter_counts.ui_local;

/// struct view_points_refresh: Owed refreshes. Written by the latch under view_lock.
#[repr(C, align(16))]
pub struct Refresh {
    pub owed: Member<u32>,
    pub sector_moves: Member<u64>,
}
#[unsafe(no_mangle)]
pub static view_points_refresh: Refresh = Refresh { owed: Member::new(0), sector_moves: Member::new(0) };
pub static view_refresh_owed: &Member<u32> = &view_points_refresh.owed;
pub static view_sector_moves: &Member<u64> = &view_points_refresh.sector_moves;

/// struct view_points_phantoms: Phantom players. Written by their arm before the first step; moves and gone by the latch.
#[repr(C, align(16))]
pub struct Phantoms {
    pub routes: Member<[ExtraRoute; VIEW_EXTRA_MAX]>,
    pub players: Member<u32>,
    pub hop: Member<u32>,
    pub stagger: Member<u32>,
    pub zone: Member<[*mut c_void; VIEW_EXTRA_MAX]>,
    pub moves: Member<u64>,
    pub gone: Member<u64>,
    pub lookup: Member<ExtraLookup>,
}
#[unsafe(no_mangle)]
pub static view_points_phantoms: Phantoms = Phantoms {
    routes: Member::new([ExtraRoute::ZERO; VIEW_EXTRA_MAX]),
    players: Member::new(0),
    hop: Member::new(0),
    stagger: Member::new(0),
    zone: Member::new([null_mut(); VIEW_EXTRA_MAX]),
    moves: Member::new(0),
    gone: Member::new(0),
    lookup: Member::new(Some(crate::phantoms::extra_engine_lookup_c)),
};
pub static view_extra_routes: &Member<[ExtraRoute; VIEW_EXTRA_MAX]> = &view_points_phantoms.routes;
pub static view_extra_players: &Member<u32> = &view_points_phantoms.players;
pub static view_extra_hop: &Member<u32> = &view_points_phantoms.hop;
pub static view_extra_stagger: &Member<u32> = &view_points_phantoms.stagger;
pub static view_extra_zone: &Member<[*mut c_void; VIEW_EXTRA_MAX]> = &view_points_phantoms.zone;
pub static view_extra_moves: &Member<u64> = &view_points_phantoms.moves;
pub static view_extra_gone: &Member<u64> = &view_points_phantoms.gone;
pub static view_extra_lookup: &Member<ExtraLookup> = &view_points_phantoms.lookup;

/// struct view_points_source: Where view points come from. Written by the arms before the first step; counts by the latch.
#[repr(C, align(16))]
pub struct Source {
    pub mode: Member<c_int>,
    pub armed: Member<c_int>,
    pub ship_misses: Member<u64>,
    pub slot_mask: Member<u32>,
    pub masked: Member<u64>,
    pub nobody: Member<u64>,
    pub nobody_mask: Member<u32>,
}
#[unsafe(no_mangle)]
pub static view_points_source: Source = Source {
    mode: Member::new(0),
    armed: Member::new(0),
    ship_misses: Member::new(0),
    slot_mask: Member::new(VIEW_MASK_ALL),
    masked: Member::new(0),
    nobody: Member::new(0),
    nobody_mask: Member::new(0),
};
pub static view_source_mode: &Member<c_int> = &view_points_source.mode;
pub static view_source_armed: &Member<c_int> = &view_points_source.armed;
pub static view_ship_misses: &Member<u64> = &view_points_source.ship_misses;
pub static view_slot_mask: &Member<u32> = &view_points_source.slot_mask;
pub static view_masked: &Member<u64> = &view_points_source.masked;
pub static view_nobody: &Member<u64> = &view_points_source.nobody;
pub static view_nobody_mask: &Member<u32> = &view_points_source.nobody_mask;
/// Layout facts the C side checks against its own declarations (test_x4_rust.c).
#[unsafe(no_mangle)]
pub static x4vp_layout: Table<[u32; 8]> = Table([
    size_of::<ViewRow>() as u32,
    size_of::<RowSeen>() as u32,
    size_of::<Caller>() as u32,
    size_of::<ExtraRoute>() as u32,
    0,  // (was the site table's row: the sites are the C library's now)
    0,  // (was the pin table's row)
    40, // the CRITICAL_SECTION inside Lock (its storage is 16-aligned, so the static is 48 bytes)
    VIEW_MAX as u32,
]);
