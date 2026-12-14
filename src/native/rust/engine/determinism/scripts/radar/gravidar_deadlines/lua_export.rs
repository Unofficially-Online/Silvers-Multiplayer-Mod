//! The gate.* methods of gravidar deadlines (C: determinism/scripts/radar/lua/gravidar_deadlines_lua.h).
use x4::lua::Lua;

use super::c_api;
use super::deadlines_arm::arm;
use super::status_write::status;

/// Bytes of the status row's buffer.
const STATUS_BYTES: usize = 1536;

/// gate.gravidar_deadlines(): arm the hook before the load; 1 armed.
pub fn gravidar_deadlines(lua: &mut Lua) -> i32 {
    let armed = arm();
    lua.push_flag(armed);
    1
}

/// gate.gravidar_deadlines_status(): the status row, or nil.
pub fn gravidar_deadlines_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; STATUS_BYTES];
    lua.push_status_row(c"gravidar_deadlines_status", &mut out, |row| {
        if c_api::accept_ui() != 0 {
            status(row);
            row.end()
        } else {
            0
        }
    });
    1
}
