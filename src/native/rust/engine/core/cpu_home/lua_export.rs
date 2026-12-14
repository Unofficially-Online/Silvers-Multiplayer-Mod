//! The gate.* methods of CPU home (C: core/lua/cpu_home_lua.h).
use x4::Row;
use x4::float::to_i32_c;
use x4::lua::Lua;

use super::arm_tick::arm;
use super::c_api;
use super::status_write::status;

/// Bytes of gate.cpu_home's answer.
const ARM_BYTES: usize = 256;
/// Bytes of gate.cpu_home_status's row.
const STATUS_BYTES: usize = 320;

/// gate.cpu_home(home, own): arming on the UI thread; the status row, or nil.
pub fn cpu_home(lua: &mut Lua) -> i32 {
    let mut out = [0u8; ARM_BYTES];
    let mut n = 0;
    if c_api::accept_ui() {
        arm(to_i32_c(lua.number(1)), to_i32_c(lua.number(2)));
        let mut row = Row::begin(&mut out);
        status(&mut row);
        n = row.end() as usize;
    }
    if n != 0 {
        lua.push_text(&out[..n]);
    } else {
        lua.push_nil();
    }
    1
}

/// gate.cpu_home_status(): the status row, or nil.
pub fn cpu_home_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; STATUS_BYTES];
    lua.push_status_row(c"cpu_home_status", &mut out, |row| {
        if c_api::accept_ui() {
            status(row);
            row.end()
        } else {
            0
        }
    });
    1
}
