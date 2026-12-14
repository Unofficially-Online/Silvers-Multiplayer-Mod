//! The Lua methods gate.scan_long(1), gate.scan_long_look() and gate.scan_long_status() (C's
//! lua/scan_long_lua.h; UI thread).
use x4::Row;
use x4::lua::Lua;

use super::c_api;
use super::module_arm::arm;
use super::status_write::{look, status};

/// Bytes of the look buffer (C's char text[192]).
const LOOK_BYTES: usize = 192;
/// Bytes of the status buffer (C's char text[1536]).
const STATUS_BYTES: usize = 1536;

/// gate.scan_long(1): 1 when armed (the probe, after the stock slots and the UI replay) (C: lua_scan_long).
pub fn scan_long(lua: &mut Lua) -> i32 {
    let armed = lua.number(1) == 1.0 && c_api::accept_ui() && arm();
    lua.push_flag(armed);
    1
}

/// gate.scan_long_look(): this client's own charge as its screen shows it, or nil (C: lua_scan_long_look).
pub fn scan_long_look(lua: &mut Lua) -> i32 {
    let mut text = [0u8; LOOK_BYTES];
    let mut length = 0;
    if c_api::accept_ui()
        && let Some(now) = c_api::frame_time()
    {
        let mut row = Row::begin(&mut text);
        look(&mut row, c_api::own_slot(), now);
        length = row.length();
    }
    if length > 0 && (length as usize) < LOOK_BYTES {
        lua.push_text(&text[..length as usize]);
    } else {
        lua.push_nil();
    }
    1
}

/// gate.scan_long_status(): the status row, or nil (C: lua_scan_long_status).
pub fn scan_long_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; STATUS_BYTES];
    lua.push_status_row(c"scan_long_status", &mut out, |row| {
        status(row);
        row.end()
    });
    1
}
