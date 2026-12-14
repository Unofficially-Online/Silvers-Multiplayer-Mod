//! The gate.island_order Lua methods (UI thread): arming and the status row (C: island_order_lua.h).
use x4::lua::Lua;

use super::c_api;
use super::hook_arm::arm;
use super::status_write::write_status;

/// gate.island_order(): 1 armed, 0 refused.
pub fn island_order(lua: &mut Lua) -> i32 {
    let armed = arm();
    lua.push_flag(armed);
    1
}

/// gate.island_order_status(): the ISLAND_ORDER row, or nil.
pub fn island_order_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; 384];
    lua.push_status_row(c"island_order_status", &mut out, |row| {
        if c_api::accept_ui() != 0 {
            write_status(row);
            row.end()
        } else {
            0
        }
    });
    1
}
