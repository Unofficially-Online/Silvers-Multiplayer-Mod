//! gate.ui_holds(1) and gate.ui_holds_status(), from the probe on the UI thread.
use x4::lua::Lua;

use super::c_api;
use super::holds_arm::arm;
use super::status_write::write_status;

/// gate.ui_holds_status's buffer (C's `char out[192]`).
const STATUS_BYTES: usize = 192;

/// gate.ui_holds(1): what a client's UI refers to holds no temporary component; 1 armed.
pub fn ui_holds(lua: &mut Lua) -> i32 {
    let on = lua.number(1);
    lua.push_flag(c_api::accept_ui() != 0 && on == 1.0 && arm());
    1
}

/// gate.ui_holds_status(): the UI_HOLDS row and UI_HOLDS_ARMED.
pub fn ui_holds_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; STATUS_BYTES];
    lua.push_status_row(c"ui_holds_status", &mut out, |row| {
        if c_api::accept_ui() != 0 { write_status(row) } else { 0 }
    });
    1
}
