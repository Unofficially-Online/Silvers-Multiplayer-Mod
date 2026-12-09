//! What foot figure keeps. Arming and restore on the UI thread; the own figure's ID written by the UI thread and
//! read by the frame and render threads; the cell refreshed on the frame thread before X4's picks; counters
//! interlocked (the stubs bump two of them from X4's frame thread).
use x4::{Address, AtomicI64, CText, Cell, Flag};

use super::c_api::{BodyFn, CasFn, DrawFn, LookupFn};
use super::types::{PICK_SITES, STORE_BYTES};

/// The module's state.
#[repr(C, align(16))]
pub struct State {
    /// X4's NPC draw (or a C test's), called by the hooked draw slot; set at arming (UI thread).
    pub native: Cell<Option<DrawFn>>,
    /// X4's body queueing (or a C test's), called by the hooked body call; set at arming (UI thread).
    pub body_native: Cell<Option<BodyFn>>,
    /// The own figure's runtime ID, 0 none (UI thread writes; frame and render threads read; interlocked).
    pub own_id: AtomicI64,
    /// Bodies left out of the draw (render thread, interlocked).
    pub skips: AtomicI64,
    /// The draw slot and the body call are ours (UI thread).
    pub installed: Flag,
    /// The body call's patched bytes as pilot_present's site install wrote them (UI thread).
    pub site_patched: Cell<[u8; STORE_BYTES]>,
    /// The figure's own near page for the picks' stubs, null before the first arming (UI thread).
    pub page: Cell<Address>,
    /// Each pick's exclude store as X4 had it (UI thread at arming).
    pub pick_store: Cell<[[u8; STORE_BYTES]; PICK_SITES]>,
    /// Each pick's jump to its stub as written (UI thread at arming).
    pub pick_patched: Cell<[[u8; STORE_BYTES]; PICK_SITES]>,
    /// The four picks' jumps are ours (UI thread).
    pub picks_installed: Flag,
    /// The own figure the stubs put in the exclude, null none (frame thread before each pick; the stubs read it).
    pub pick_cell: Cell<Address>,
    /// Why the last arming was refused, "-" none (UI thread; the status row).
    pub why: Cell<CText>,
    /// Where the last refusal was, 0 none (UI thread; the status row).
    pub why_rva: Cell<u32>,
    /// A C test's compare-and-swap, None: pilot_stock_view's (tests).
    pub cas: Cell<Option<CasFn>>,
    /// Stubs that put the own figure in the exclude (X4's frame thread, interlocked by the stub).
    pub pick_named: AtomicI64,
    /// Stubs that kept X4's exclude (X4's frame thread, interlocked by the stub).
    pub pick_kept: AtomicI64,
    /// Refreshes of the cell (frame thread, interlocked).
    pub pick_refreshes: AtomicI64,
    /// A C test's lookup of an ID, None: the render shots' registry (tests).
    pub lookup: Cell<Option<LookupFn>>,
}

/// The one state.
pub static STATE: State = State {
    native: Cell::new(None),
    body_native: Cell::new(None),
    own_id: AtomicI64::new(0),
    skips: AtomicI64::new(0),
    installed: Flag::new(false),
    site_patched: Cell::new([0; STORE_BYTES]),
    page: Cell::new(Address::NULL),
    pick_store: Cell::new([[0; STORE_BYTES]; PICK_SITES]),
    pick_patched: Cell::new([[0; STORE_BYTES]; PICK_SITES]),
    picks_installed: Flag::new(false),
    pick_cell: Cell::new(Address::NULL),
    why: Cell::new(CText::of(c"-")),
    why_rva: Cell::new(0),
    cas: Cell::new(None),
    pick_named: AtomicI64::new(0),
    pick_kept: AtomicI64::new(0),
    pick_refreshes: AtomicI64::new(0),
    lookup: Cell::new(None),
};
