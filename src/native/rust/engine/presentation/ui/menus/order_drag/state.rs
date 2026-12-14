//! What order drag keeps: the page, the entry's install, the dragged order and its place, the drawings, and the
//! test seams. The UI thread writes everything; X4's map calls the hook on the UI thread too.
use x4::{Address, AtomicI64, AtomicU64, CText, Cell};

use super::c_api::{ComponentFn, LocationFn, ShipFn};
use super::types::ENTRY_BYTES;

/// The module's state.
#[repr(C, align(16))]
pub struct State {
    /// The module's own near page, null none (odrag_page; pilot_slots' pslot_alloc_page gives it).
    pub page: Cell<Address>,
    /// The entry holds our jump (odrag_installed).
    pub installed: Cell<i32>,
    /// The entry's first bytes as ours (odrag_patched).
    pub patched: Cell<[u8; ENTRY_BYTES]>,
    /// The arming step that failed, or "-" (odrag_why).
    pub why: Cell<CText>,
    /// The dragged order's ID, 0 none (odrag_order).
    pub order: AtomicU64,
    /// The component the dragged place is in (odrag_at).
    pub at: AtomicU64,
    /// The place under the mouse (odrag_place).
    pub place: Cell<[f32; 3]>,
    /// The map's drawings of the dragged order (odrag_drawn; interlocked).
    pub drawn: AtomicI64,
    /// Tests: X4's location function (odrag_original_test).
    pub original_test: Cell<Option<LocationFn>>,
    /// Tests: the component of an ID (odrag_component_test).
    pub component_test: Cell<Option<ComponentFn>>,
    /// Tests: the ship class test (odrag_ship_test).
    pub ship_test: Cell<Option<ShipFn>>,
}

/// The one state.
pub static STATE: State = State {
    page: Cell::new(Address::new(0)),
    installed: Cell::new(0),
    patched: Cell::new([0; ENTRY_BYTES]),
    why: Cell::new(CText::of(c"-")),
    order: AtomicU64::new(0),
    at: AtomicU64::new(0),
    place: Cell::new([0.0; 3]),
    drawn: AtomicI64::new(0),
    original_test: Cell::new(None),
    component_test: Cell::new(None),
    ship_test: Cell::new(None),
};
