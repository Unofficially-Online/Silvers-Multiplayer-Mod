//! The gate.traffic_signal Lua methods (UI thread): the arm and the status row (C: lua/traffic_signal_lua.h).
use x4::lua::Lua;

use super::c_api;
use super::signal_arm::arm;
use super::status_write::write_status;

/// The status method's buffer (C's `char out[256]`).
const OUT: usize = 256;

/// gate.traffic_signal(): 1 armed, 0 refused.
pub fn traffic_signal(lua: &mut Lua) -> i32 {
    let armed = c_api::accept_ui() && arm();
    lua.push_flag(armed);
    1
}

/// gate.traffic_signal_status(): the TRAFFIC_SIGNAL row through srow_done, or nil.
pub fn traffic_signal_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; OUT];
    lua.push_status_row(c"traffic_signal_status", &mut out, |row| {
        write_status(row);
        row.end()
    });
    1
}
