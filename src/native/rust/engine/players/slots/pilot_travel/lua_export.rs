//! The Lua methods gate.pilot_travel() and gate.pilot_travel_status() (UI thread; 0 or nil on another thread).
use x4::Row;
use x4::lua::Lua;

use super::c_api;
use super::status_write::status;

/// The status row's buffer (C's `char out[1024]`).
const STATUS_BYTES: usize = 1024;

/// gate.pilot_travel(): arms the module before the snapshot load and the first frame; 1 armed (lua_pilot_travel).
pub fn pilot_travel(lua: &mut Lua) -> i32 {
    lua.push_flag(c_api::accept_ui() != 0 && c_api::arm() != 0);
    1
}

/// gate.pilot_travel_status(): the PILOT_TRAVEL row, nil when it is empty or off the UI thread.
pub fn pilot_travel_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; STATUS_BYTES];
    let n = if c_api::accept_ui() != 0 {
        let mut row = Row::begin(&mut out);
        status(&mut row);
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
