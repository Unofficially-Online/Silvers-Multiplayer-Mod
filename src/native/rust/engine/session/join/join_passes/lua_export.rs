//! The Lua surface (UI thread, the probe): gate.join_passes_admit(1), gate.join_passes_status().
use x4::Row;
use x4::lua::Lua;

use super::admission_arm::arm;
use super::c_api::accept_ui;
use super::status_write::write_status;

/// Bytes of the status method's buffer (C's `char out[160]`).
const STATUS_BYTES: usize = 160;

/// gate.join_passes_admit(1) (C's lua_join_passes_admit): 1 when armed (UI thread, argument exactly 1).
pub fn join_passes_admit(lua: &mut Lua) -> i32 {
    let on = lua.number(1);
    let ok = accept_ui() != 0 && on == 1.0 && arm();
    lua.push_flag(ok);
    1
}

/// gate.join_passes_status() (C's lua_join_passes_status): the status fields, or nil off the UI thread or when they
/// do not fit 160 bytes.
pub fn join_passes_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; STATUS_BYTES];
    let n = if accept_ui() != 0 {
        let mut row = Row::begin(&mut out);
        write_status(&mut row)
    } else {
        0
    };
    if n > 0 && (n as usize) < STATUS_BYTES {
        lua.push_text(&out[..n as usize]);
    } else {
        lua.push_nil();
    }
    1
}
