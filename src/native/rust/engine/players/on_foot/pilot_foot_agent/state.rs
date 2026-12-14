//! What foot agent keeps: X4's three functions (set at install; tests set their own) and per slot where its agent
//! was last its own (the UI thread, before the slot's Move). Its installed flag and counters are pilot_foot_body's.
use x4::{Address, Cell};

use super::c_api::{HelperFn, RemoveFn, WalkableFn};
use super::types::{LAST_SLOT, Place};

/// The places' entries: index = slot number (0 and 1 unused).
pub const ENTRIES: usize = LAST_SLOT as usize + 1;

/// The module's state.
#[repr(C, align(16))]
pub struct State {
    /// X4's walkable an entity stands in (0x75b5f0), set at install.
    pub walkable: Cell<Option<WalkableFn>>,
    /// X4's nav helper of a walkable (0x75b300), set at install.
    pub helper: Cell<Option<HelperFn>>,
    /// X4's removal of a crowd agent (0x10869d0), set at install.
    pub remove: Cell<Option<RemoveFn>>,
    /// Tests: the cache object in place of X4's nav mesh cache (null: X4's).
    pub cache_test: Cell<Address>,
    /// Per slot: where its agent was last its own.
    pub places: [Place; ENTRIES],
}

/// The one state.
pub static STATE: State = State {
    walkable: Cell::new(None),
    helper: Cell::new(None),
    remove: Cell::new(None),
    cache_test: Cell::new(Address::NULL),
    places: [const { Place::new() }; ENTRIES],
};
