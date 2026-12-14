//! The Lua methods gate.undock_screen(1) (arming, on in every session) and gate.undock_screen_status.
use x4::lua::Lua;

use super::c_api;
use super::hooks_install::arm;

/// gate.undock_screen(1): 1 when the entry is hooked.
pub fn undock_screen(lua: &mut Lua) -> i32 {
    let armed = lua.number(1) == 1.0 && c_api::accept_ui() != 0 && arm();
    lua.push_flag(armed);
    1
}

/// gate.undock_screen_status(): the status row, empty when it does not fit.
pub fn undock_screen_status(lua: &mut Lua) -> i32 {
    let (out, n) = c_api::status_done();
    lua.push_text(&out[..n]);
    1
}
