//! The Lua methods gate.display_clock and gate.display_clock_status (UI thread; lua/display_clock_lua.h).
use x4::float::to_i32_c;
use x4::lua::Lua;

use super::c_api;
use super::hooks_install::arm;

/// gate.display_clock(1|0): the display clock for named draws on or off; 1 when set (lua_display_clock).
pub fn display_clock(lua: &mut Lua) -> i32 {
    let mode = lua.number(1);
    let ok = c_api::accept_ui() != 0 && (mode == 0.0 || mode == 1.0) && arm(to_i32_c(mode) != 0);
    lua.push_flag(ok);
    1
}

/// gate.display_clock_status(): the DISPLAY_CLOCK row as srow_done keeps it, nil when none.
pub fn display_clock_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; c_api::STATUS_BYTES];
    let n = c_api::status_done(&mut out);
    if n != 0 {
        lua.push_text(&out[..n]);
    } else {
        lua.push_nil();
    }
    1
}
