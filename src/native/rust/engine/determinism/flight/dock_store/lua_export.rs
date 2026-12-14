//! The gate.dock_store Lua methods (UI thread): arming and the status row (C: lua/dock_store_lua.h).
use x4::Row;
use x4::lua::Lua;

use super::c_api;
use super::status_write::write_status;
use super::store_arm::arm;

/// The status method's buffer (C's `char out[512]`).
const OUT: usize = 512;

/// gate.dock_store(observe): 1 armed (observe: 1 counts only), 0 refused or not the UI's turn.
pub fn dock_store(lua: &mut Lua) -> i32 {
    let armed = c_api::accept_ui() != 0 && arm(i32::from(lua.number(1) == 1.0));
    lua.push_flag(armed);
    1
}

/// gate.dock_store_status(): the DOCK_STORE row, or nil.
pub fn dock_store_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; OUT];
    let n = if c_api::accept_ui() != 0 {
        let mut row = Row::begin(&mut out);
        write_status(&mut row);
        row.end()
    } else {
        0
    };
    if n != 0 {
        lua.push_text(&out[..n as usize]);
    } else {
        lua.push_nil();
    }
    1
}
