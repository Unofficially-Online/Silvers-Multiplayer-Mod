//! The Lua methods gate.pilot_early(on) and gate.pilot_early_status() (C's lua/pilot_early_lua.h).
use x4::lua::Lua;

use super::early_arm::configure;
use super::status_write::status;

/// Bytes of the status buffer (C's char out[640]).
const STATUS_BYTES: usize = 640;

/// gate.pilot_early(on): 1 when on is 0 or 1 and pilot early took it, else 0 (C's lua_pilot_early).
pub fn pilot_early(lua: &mut Lua) -> i32 {
    let on = lua.number(1);
    lua.push_flag((on == 0.0 || on == 1.0) && configure(on == 1.0));
    1
}

/// gate.pilot_early_status(): its row, or nil (C's lua_pilot_early_status).
pub fn pilot_early_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; STATUS_BYTES];
    lua.push_status_row(c"pilot_early_status", &mut out, |row| {
        status(row);
        row.end()
    });
    1
}
