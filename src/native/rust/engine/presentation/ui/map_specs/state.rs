//! What map specs keeps: the hook's state (frame thread at arming and at the stop; kept C writes the page and the
//! jump), the call counters (any thread, atomic as C's Interlocked), what the map asked for (frame thread).
use core::ffi::{c_int, c_uint};
use core::sync::atomic::AtomicI64;

use x4::{Address, CText, Cell};

use super::c_api::{ClassFn, SpecFn};
use super::types::{WANTS, Want};

/// The view scopes view_points tells apart (its VIEW_UI_SCOPES).
pub const SCOPES: usize = 7;

/// The module's state.
#[repr(C, align(16))]
pub struct State {
    /// The entry's jump (kept C's arm writes it).
    pub patched: Cell<[u8; 5]>,
    /// This module's near page (kept C's arm takes it from pilot_slots).
    pub page: Cell<Address>,
    /// The entry jumps to us.
    pub installed: Cell<c_int>,
    /// MODE_OFF, MODE_BLOCK or MODE_OBSERVE.
    pub mode: Cell<c_int>,
    /// Why arming failed ("-" when it did not).
    pub why: Cell<CText>,
    /// Calls of AddCacheSpecification.
    pub calls: AtomicI64,
    /// Calls of the view kind.
    pub views: AtomicI64,
    /// Calls of the view kind from a client-local scope.
    pub local: AtomicI64,
    /// Calls refused.
    pub refused: AtomicI64,
    /// Client-local calls per scope.
    pub scope: [AtomicI64; SCOPES],
    /// tick << 8 | scope of the last client-local view call.
    pub last: AtomicI64,
    /// Tests: X4's function.
    pub original_test: Cell<Option<SpecFn>>,
    /// Tests: the scope.
    pub scope_test: Cell<Option<extern "C" fn() -> c_uint>>,
    /// What this client's map asked for.
    pub wants: [Want; WANTS],
    /// Refused asks for a sector.
    pub asked_sector: AtomicI64,
    /// Refused asks for a highway.
    pub asked_highway: AtomicI64,
    /// Refused asks for anything else.
    pub asked_other: AtomicI64,
    /// Asks dropped: every place recent.
    pub wants_full: AtomicI64,
    /// Tests: the component's class.
    pub class_test: Cell<Option<ClassFn>>,
}

/// The one state.
pub static STATE: State = State {
    patched: Cell::new([0; 5]),
    page: Cell::new(Address::new(0)),
    installed: Cell::new(0),
    mode: Cell::new(0),
    why: Cell::new(CText::of(c"-")),
    calls: AtomicI64::new(0),
    views: AtomicI64::new(0),
    local: AtomicI64::new(0),
    refused: AtomicI64::new(0),
    scope: [const { AtomicI64::new(0) }; SCOPES],
    last: AtomicI64::new(0),
    original_test: Cell::new(None),
    scope_test: Cell::new(None),
    wants: [const { Want::new() }; WANTS],
    asked_sector: AtomicI64::new(0),
    asked_highway: AtomicI64::new(0),
    asked_other: AtomicI64::new(0),
    wants_full: AtomicI64::new(0),
    class_test: Cell::new(None),
};
