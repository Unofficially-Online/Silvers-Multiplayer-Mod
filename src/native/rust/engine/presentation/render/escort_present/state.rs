//! What escort present keeps. Arming and restore on the UI thread (and the session end); the escort set written by
//! the UI thread and read by the hooks on any thread (the count published last); counters interlocked.
use x4::patch::CodePage;
use x4::{AtomicI32, AtomicI64, AtomicU64, CText, Cell, Flag};

use super::types::{MAP_SITES, MAX_ESCORTS, OwnTest, PAGE_BYTES, PATCH_BYTES};

/// The module's state.
#[repr(C, align(16))]
pub struct State {
    /// Our near page with the two stubs and the trampoline, None before the first arming (UI thread).
    pub page: Cell<Option<CodePage<PAGE_BYTES>>>,
    /// All three sites are ours (UI thread; the session end's restore clears it).
    pub armed: Flag,
    /// The "own property" test's entry jump is ours (UI thread).
    pub rel_installed: Flag,
    /// Each map colour call is ours (UI thread).
    pub map_installed: [Flag; MAP_SITES],
    /// The entry jump as written (UI thread at arming; the restore compares it).
    pub rel_patched: Cell<[u8; PATCH_BYTES]>,
    /// Each map colour call's bytes as X4 had them (UI thread at arming).
    pub map_original: Cell<[[u8; PATCH_BYTES]; MAP_SITES]>,
    /// Each map colour call as written (UI thread at arming).
    pub map_patched: Cell<[[u8; PATCH_BYTES]; MAP_SITES]>,
    /// This client's escorts' runtime IDs, the first `count` of them valid (UI thread writes, hooks read).
    pub ids: [AtomicU64; MAX_ESCORTS],
    /// How many IDs are valid: 0 while the set is rewritten, the new length last (interlocked).
    pub count: AtomicI32,
    /// "Own property" answers changed to yes (any thread, interlocked).
    pub rel_hits: AtomicI64,
    /// Map colour answers changed to yes (any thread, interlocked).
    pub map_hits: AtomicI64,
    /// Sets taken (UI thread, interlocked).
    pub sets: AtomicI64,
    /// The last refusal at arming, "-" none (UI thread; the status row).
    pub why: Cell<CText>,
    /// A C test's stand-in for X4's "own property" test, None: the trampoline (tests).
    pub rel_test: Cell<Option<OwnTest>>,
    /// A C test's stand-in for X4's player-property test, None: X4's (tests).
    pub owned_test: Cell<Option<OwnTest>>,
}

/// The one state.
pub static STATE: State = State {
    page: Cell::new(None),
    armed: Flag::new(false),
    rel_installed: Flag::new(false),
    map_installed: [const { Flag::new(false) }; MAP_SITES],
    rel_patched: Cell::new([0; PATCH_BYTES]),
    map_original: Cell::new([[0; PATCH_BYTES]; MAP_SITES]),
    map_patched: Cell::new([[0; PATCH_BYTES]; MAP_SITES]),
    ids: [const { AtomicU64::new(0) }; MAX_ESCORTS],
    count: AtomicI32::new(0),
    rel_hits: AtomicI64::new(0),
    map_hits: AtomicI64::new(0),
    sets: AtomicI64::new(0),
    why: Cell::new(CText::of(c"-")),
    rel_test: Cell::new(None),
    owned_test: Cell::new(None),
};
