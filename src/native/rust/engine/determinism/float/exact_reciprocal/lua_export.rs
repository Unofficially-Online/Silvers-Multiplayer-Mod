//! The gate.exact_reciprocal Lua methods (UI thread): arming and the status row (C: lua/exact_reciprocal_lua.h).
use x4::Row;
use x4::lua::Lua;

use super::c_api;
use super::status_write::write_status;
use super::windows_arm::arm;

/// The status method's buffer (C's `char out[640]`).
const OUT: usize = 640;

/// gate.exact_reciprocal(): 1 armed, 0 refused.
pub fn exact_reciprocal(lua: &mut Lua) -> i32 {
    let armed = arm();
    if armed {
        c_api::area_arm();
    }
    lua.push_flag(armed);
    1
}

/// gate.exact_reciprocal_status(): the EXACT_RECIPROCAL row, or nil (no srow_done: the C method has none).
pub fn exact_reciprocal_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; OUT];
    let n = if c_api::accept_ui() != 0 {
        let mut row = Row::begin(&mut out);
        write_status(&mut row);
        let length = row.end() as usize;
        if length == 0 {
            0
        } else {
            let tail = &mut out[length..];
            let extra = c_api::area_status(tail.as_mut_ptr(), tail.len());
            if extra > 0 { length + extra as usize } else { 0 }
        }
    } else {
        0
    };
    if n != 0 {
        lua.push_text(&out[..n]);
    } else {
        lua.push_nil();
    }
    1
}
