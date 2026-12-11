//! The Lua methods gate.texture_find and gate.texture_find_status (the probe, UI thread; lua/texture_find_lua.h).
use x4::lua::Lua;

use super::c_api;
use super::session_arm::arm;
use super::status_write::status;
use super::types::STATUS_BYTES;

/// gate.texture_find(): 1 when armed (or already).
pub fn texture_find(lua: &mut Lua) -> i32 {
    lua.push_flag(c_api::accept_ui() != 0 && arm());
    1
}

/// gate.texture_find_status(): the TEXTURE_FIND row as srow_done keeps it, nil when none.
pub fn texture_find_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; STATUS_BYTES];
    lua.push_status_row(c"texture_find_status", &mut out, |row| {
        status(row);
        row.end()
    });
    1
}
