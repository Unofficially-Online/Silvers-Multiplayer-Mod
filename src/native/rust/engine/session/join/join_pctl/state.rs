//! What join pctl keeps. The main thread writes at the admission; the UI thread arms before the first step and
//! reads the status row (no lock, as C).
use x4::{CText, Cell, Flag};

use super::c_api::ControllerFn;
use super::types::TEXT_BYTES;

/// The module's state (C's join_pctl.h statics and the Lua state method's static buffer).
#[repr(C, align(16))]
pub struct State {
    /// The admission pass is hooked (arm; tests).
    pub armed: Flag,
    /// Admissions that wrote the words (apply_text; tests).
    pub written: Cell<u64>,
    /// What the last admission did (admit, apply_text; tests, also NULL).
    pub why: Cell<CText>,
    /// The controller's finder as the C tests replace it; None = X4's (pilot_player_controller).
    pub controller: Cell<Option<ControllerFn>>,
    /// The received line's copy, 0-terminated (admit, main thread).
    pub text: Cell<[u8; TEXT_BYTES]>,
    /// gate.join_pctl_state()'s buffer (UI thread; C's function-static `out`).
    pub lua_text: Cell<[u8; TEXT_BYTES]>,
}

/// The one state.
pub static STATE: State = State {
    armed: Flag::new(false),
    written: Cell::new(0),
    why: Cell::new(CText::of(c"-")),
    controller: Cell::new(None),
    text: Cell::new([0; TEXT_BYTES]),
    lua_text: Cell::new([0; TEXT_BYTES]),
};
