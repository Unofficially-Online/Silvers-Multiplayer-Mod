//! The Lua methods gate.parked and gate.parked_status (the probe, before the boot; lua/parked_lua.h).
use x4::lua::Lua;

use super::c_api;
use super::session_arm::configure;
use super::status_write::status;
use super::types::STATUS_BYTES;

/// gate.parked(N): before the boot, one step of every N drawn (0 none); after the start it only confirms.
pub fn parked(lua: &mut Lua) -> i32 {
    let armed = configure(lua.number(1), c_api::used() != 0);
    lua.push_flag(armed);
    1
}

/// gate.parked_status(): the PARKED row as srow_done keeps it, nil when none.
pub fn parked_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; STATUS_BYTES];
    lua.push_status_row(c"parked_status", &mut out, |row| {
        status(row);
        row.end()
    });
    1
}
