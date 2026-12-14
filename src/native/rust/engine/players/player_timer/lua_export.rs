//! The gate.* methods of the player timer (C: players/lua/player_timer_lua.h).
use x4::lua::Lua;

use super::c_api;
use super::status_write::status;
use super::timer_arm::arm;

/// Bytes of the status row's buffer.
const STATUS_BYTES: usize = 512;

/// gate.player_timer(): arming, before the first admitted frame; 1 armed.
pub fn player_timer(lua: &mut Lua) -> i32 {
    let armed = arm();
    lua.push_number(f64::from(armed));
    1
}

/// gate.player_timer_status(): the module's status row, or nil.
pub fn player_timer_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; STATUS_BYTES];
    lua.push_status_row(c"player_timer_status", &mut out, |row| {
        if c_api::accept_ui() != 0 {
            status(row);
            row.end()
        } else {
            0
        }
    });
    1
}
