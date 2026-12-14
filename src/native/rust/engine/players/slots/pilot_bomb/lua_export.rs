//! The Lua methods gate.pilot_bomb(), gate.pilot_bomb_script(on) and gate.pilot_bomb_status() (UI thread).
use x4::Row;
use x4::lua::Lua;

use super::c_api;
use super::state::STATE;
use super::status_write::status;

/// The status row's buffer (C's `char out[2048]`).
const STATUS_BYTES: usize = 2048;

/// gate.pilot_bomb(): arms the module in a session with the stock piloting armed; 1 armed (lua_pilot_bomb).
pub fn pilot_bomb(lua: &mut Lua) -> i32 {
    lua.push_flag(c_api::accept_ui() != 0 && c_api::arm() != 0);
    1
}

/// gate.pilot_bomb_script(on): test only, the soft target as this client's pick; 1 when set (installed, on 0
/// or 1) (lua_pilot_bomb_script).
pub fn pilot_bomb_script(lua: &mut Lua) -> i32 {
    let on = lua.number(1);
    let ok = c_api::accept_ui() != 0 && c_api::installed() != 0 && (on == 0.0 || on == 1.0);
    if ok {
        STATE.script.set(i32::from(on == 1.0));
    }
    lua.push_flag(ok);
    1
}

/// gate.pilot_bomb_status(): the PILOT_BOMB row through srow_done, nil when it is empty (lua_pilot_bomb_status).
pub fn pilot_bomb_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; STATUS_BYTES];
    let answer = if c_api::accept_ui() != 0 {
        let mut row = Row::begin(&mut out);
        status(&mut row);
        row.end()
    } else {
        0
    };
    let n = c_api::row_done(&mut out, answer);
    if n != 0 {
        lua.push_text(&out[..n as usize]);
    } else {
        lua.push_nil();
    }
    1
}
