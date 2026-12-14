//! The Lua surface (UI thread, the probe): gate.join_pctl(1), gate.join_pctl_state(), gate.join_pctl_status().
use x4::Row;
use x4::lua::Lua;

use super::admission_arm::arm;
use super::c_api::accept_ui;
use super::lines_encode::encode_line;
use super::state::STATE;
use super::status_write::write_status;
use super::types::TEXT_BYTES;

/// Bytes of the status method's buffer (C's `char out[96]`).
const STATUS_BYTES: usize = 96;

/// gate.join_pctl(1) (C's lua_join_pctl): 1 when armed (argument exactly 1, before the first step).
pub fn join_pctl(lua: &mut Lua) -> i32 {
    let ok = lua.number(1) == 1.0 && arm();
    lua.push_flag(ok);
    1
}

/// gate.join_pctl_state() (C's lua_join_pctl_state): the saver's line, or nil off the UI thread or without one.
pub fn join_pctl_state(lua: &mut Lua) -> i32 {
    let out = STATE.lua_text.bytes_mut();
    let n = if accept_ui() != 0 { encode_line(out) } else { 0 };
    if n > 0 && (n as usize) < TEXT_BYTES {
        lua.push_text(&out[..n as usize]);
    } else {
        lua.push_nil();
    }
    1
}

/// gate.join_pctl_status() (C's lua_join_pctl_status): the status fields, or nil when they do not fit 96 bytes.
pub fn join_pctl_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; STATUS_BYTES];
    let n = {
        let mut row = Row::begin(&mut out);
        write_status(&mut row)
    };
    if n > 0 && (n as usize) < STATUS_BYTES {
        lua.push_text(&out[..n as usize]);
    } else {
        lua.push_nil();
    }
    1
}
