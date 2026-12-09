//! What the HUD events keep. UI thread only.
use core::ffi::c_int;

use x4::c::Opaque;
use x4::{CText, Cell, Flag};

use super::c_api::{MissionTable, NO_TABLE};
use super::types::KINDS;

/// The module's state.
#[repr(C, align(16))]
pub struct State {
    /// The raise pins were checked (once).
    pub checked: Flag,
    /// The raise pins' answer; dropped by a fault in X4's raise.
    pub ok: Flag,
    /// Why the last call refused, "-" none (C tests set NULL).
    pub why: Cell<CText>,
    /// Events raised, by kind.
    pub raised: Cell<[u64; KINDS]>,
    /// Calls refused.
    pub refused: Cell<u64>,
    /// Tests only: this client's own slot.
    pub own_slot_test: Cell<Option<extern "C" fn() -> c_int>>,
    /// Tests only: the UI's controller.
    pub controller_test: Cell<Option<extern "C" fn() -> Opaque>>,
    /// Tests only: X4's functions, the manager and the scope (a C hudev_mission_fns; null: X4's).
    pub mission_test: Cell<MissionTable>,
    /// The mission pins were checked (once).
    pub mission_checked: Flag,
    /// The mission pins' answer; dropped by a fault while posting.
    pub mission_ok: Flag,
    /// Mission events posted.
    pub missions: Cell<u64>,
    /// The mission the last post showed.
    pub mission_shown: Cell<u64>,
}

/// The one state.
pub static STATE: State = State {
    checked: Flag::new(false),
    ok: Flag::new(false),
    why: Cell::new(CText::of(c"-")),
    raised: Cell::new([0; KINDS]),
    refused: Cell::new(0),
    own_slot_test: Cell::new(None),
    controller_test: Cell::new(None),
    mission_test: Cell::new(NO_TABLE),
    mission_checked: Flag::new(false),
    mission_ok: Flag::new(false),
    missions: Cell::new(0),
    mission_shown: Cell::new(0),
};
