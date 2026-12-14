//! The gate.decimal Lua methods (UI thread): arming and the status row (C: lua/decimal_lua.h).
use x4::Row;
use x4::lua::Lua;

use super::c_api;
use super::entries_arm::arm;
use super::status_write::write_status;

/// The status method's buffer (C's `char out[256]`).
const OUT: usize = 256;

/// gate.decimal(): 1 armed, 0 refused.
pub fn decimal(lua: &mut Lua) -> i32 {
    let armed = arm();
    lua.push_flag(armed);
    1
}

/// gate.decimal_status(): the DECIMAL row, or nil.
pub fn decimal_status(lua: &mut Lua) -> i32 {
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
