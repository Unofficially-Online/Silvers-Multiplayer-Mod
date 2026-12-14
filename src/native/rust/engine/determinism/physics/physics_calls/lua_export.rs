//! The Lua methods gate.physics_calls and gate.physics_calls_status (the probe, UI thread;
//! lua/physics_calls_lua.h).
use x4::lua::Lua;

use super::c_api;
use super::session_arm::arm;
use super::status_write::status;
use super::types::STATUS_BYTES;

/// gate.physics_calls(): 1 when armed (or already).
pub fn physics_calls(lua: &mut Lua) -> i32 {
    lua.push_flag(c_api::accept_ui() != 0 && arm());
    1
}

/// gate.physics_calls_status(): the PHYSICS_CALLS row as srow_done keeps it, nil when none.
pub fn physics_calls_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; STATUS_BYTES];
    lua.push_status_row(c"physics_calls_status", &mut out, |row| {
        status(row);
        row.end()
    });
    1
}
