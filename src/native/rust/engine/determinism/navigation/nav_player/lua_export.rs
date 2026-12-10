//! The gate.* methods of player navigation upkeep (C: determinism/navigation/lua/nav_player_lua.h).
use x4::lua::Lua;

use super::c_api;
use super::player_arm::arm;
use super::status_write::status;

/// Bytes of the status row's buffer.
const STATUS_BYTES: usize = 512;

/// gate.nav_player(): after nav_cadence, before the first frame; 1 armed.
pub fn nav_player(lua: &mut Lua) -> i32 {
    let armed = arm();
    lua.push_flag(armed);
    1
}

/// gate.nav_player_status(): the module's status row, or nil.
pub fn nav_player_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; STATUS_BYTES];
    lua.push_status_row(c"nav_player_status", &mut out, |row| {
        if c_api::accept_ui() != 0 {
            status(row);
            row.end()
        } else {
            0
        }
    });
    1
}
