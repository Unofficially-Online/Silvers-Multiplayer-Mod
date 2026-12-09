//! What foot doors keeps: X4's functions and the trampoline (set at install on the UI thread; C tests set their own),
//! the entry's jump as written, and the last trigger's answer (main thread, in the players' trigger walk).
use x4::Cell;

use super::c_api::{FilterFn, PresentFn, RoomFn, SlotAtFn, WalkerFn};
use super::types::{HEAD_BYTES, Kept};
use super::walkers_find::{slot_near, walker};

/// The module's state.
#[repr(C, align(16))]
pub struct State {
    /// X4's own presence test through the trampoline (or a C test's), set at install.
    pub native: Cell<Option<PresentFn>>,
    /// The entry's jump to the wrapper as written (UI thread at install; the restore compares it).
    pub patched: Cell<[u8; HEAD_BYTES]>,
    /// The last trigger's answer.
    pub last: Kept,
    /// Who walks in slot k (C's pfdoor_walker; a C test sets its own; pilot_foot_people asks it too).
    pub walker_of: Cell<Option<WalkerFn>>,
    /// X4's room of an entity, set at install (a C test may set its own).
    pub room: Cell<Option<RoomFn>>,
    /// X4's trigger filter, set at install (a C test may set its own).
    pub filter: Cell<Option<FilterFn>>,
    /// X4's test for a slot's player (C's pfdoor_slot_near; a C test sets its own).
    pub slot_at: Cell<Option<SlotAtFn>>,
}

/// The one state.
pub static STATE: State = State {
    native: Cell::new(None),
    patched: Cell::new([0; HEAD_BYTES]),
    last: Kept::new(),
    walker_of: Cell::new(Some(walker as WalkerFn)),
    room: Cell::new(None),
    filter: Cell::new(None),
    slot_at: Cell::new(Some(slot_near as SlotAtFn)),
};
