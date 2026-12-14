//! What anim listeners keeps: the hook (UI thread at arming, the stop's restore; kept C writes the jump), the
//! status counters (the thread that sets a state, atomic as C's Interlocked; the last hold's fields plain), the
//! served posts' digest and ring, the watch list and its rows, the tests' seams.
use core::ffi::{c_int, c_uint};
use core::sync::atomic::AtomicI64;

use x4::{CText, Cell};

use super::c_api::{CaptureTest, ScopeTest, ServeFn};
use super::types::{FNV_OFFSET, RING, ServedRow, WATCH_MAX, WATCH_RING, WatchRow};

/// The view scopes view_points tells apart (VIEW_UI_SCOPES).
pub const SCOPES: usize = 7;

/// The module's state.
#[repr(C, align(16))]
pub struct State {
    /// The entry's jump (kept C's arm writes it).
    pub patched: Cell<[u8; 5]>,
    /// The entry jumps to us.
    pub installed: Cell<c_int>,
    /// Why arming failed ("-" when it did not).
    pub why: Cell<CText>,
    /// Calls of the serve function.
    pub calls: AtomicI64,
    /// Calls with listeners waiting.
    pub waiting: AtomicI64,
    /// Calls held per view scope.
    pub held: [AtomicI64; SCOPES],
    /// Calls held under a cache build.
    pub held_cache: AtomicI64,
    /// 1: posts under a cache build are held too; 0 ('scopes'): the scopes only.
    pub cache_rule: Cell<c_int>,
    /// The last hold's tick.
    pub last_tick: Cell<u64>,
    /// The last hold's state word.
    pub last_state: Cell<u64>,
    /// The last hold's scope (SCOPES: a cache build).
    pub last_scope: Cell<c_uint>,
    /// Posts served.
    pub served: AtomicI64,
    /// FNV-1a over every served post.
    pub served_digest: Cell<u64>,
    /// The served posts' ring.
    pub ring: [ServedRow; RING],
    /// Tests: X4's function.
    pub original_test: Cell<Option<ServeFn>>,
    /// Tests: the scope.
    pub scope_test: Cell<Option<ScopeTest>>,
    /// Tests: the stack.
    pub capture_test: Cell<Option<CaptureTest>>,
    /// The watched objects' runtime IDs (UI thread, Lua).
    pub watch: Cell<[u64; WATCH_MAX]>,
    /// Watched objects listed.
    pub watch_count: Cell<c_uint>,
    /// The set-state rows' ring.
    pub watch_ring: [WatchRow; WATCH_RING],
    /// Set-state rows written.
    pub watch_rows: AtomicI64,
}

/// The one state.
pub static STATE: State = State {
    patched: Cell::new([0; 5]),
    installed: Cell::new(0),
    why: Cell::new(CText::of(c"-")),
    calls: AtomicI64::new(0),
    waiting: AtomicI64::new(0),
    held: [const { AtomicI64::new(0) }; SCOPES],
    held_cache: AtomicI64::new(0),
    cache_rule: Cell::new(1),
    last_tick: Cell::new(0),
    last_state: Cell::new(0),
    last_scope: Cell::new(0),
    served: AtomicI64::new(0),
    served_digest: Cell::new(FNV_OFFSET),
    ring: [const { ServedRow::new() }; RING],
    original_test: Cell::new(None),
    scope_test: Cell::new(None),
    capture_test: Cell::new(None),
    watch: Cell::new([0; WATCH_MAX]),
    watch_count: Cell::new(0),
    watch_ring: [const { WatchRow::new() }; WATCH_RING],
    watch_rows: AtomicI64::new(0),
};
