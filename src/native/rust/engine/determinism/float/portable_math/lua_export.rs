//! The gate.portable_math Lua methods (UI thread): arming and the status row (C: lua/portable_math_lua.h).
use x4::Row;
use x4::lua::Lua;

use super::c_api;
use super::entries_arm::arm;
use super::status_write::write_status;

/// Room for the original status and optional cache counters.
const OUT: usize = 512;

/// gate.portable_math(): 1 armed, 0 refused.
pub fn portable_math(lua: &mut Lua) -> i32 {
    let armed = arm();
    lua.push_flag(armed);
    1
}

/// gate.portable_math_status(): the PORTABLE_MATH row, or nil (no srow_done: the C method has none).
pub fn portable_math_status(lua: &mut Lua) -> i32 {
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
