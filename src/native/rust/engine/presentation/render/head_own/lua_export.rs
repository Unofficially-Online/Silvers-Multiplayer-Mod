//! The Lua methods gate.head_own and gate.head_own_status (UI thread; presentation/render/lua/head_own_lua.h).
use x4::float::to_i32_c;
use x4::lua::Lua;

use super::c_api;
use super::hooks_install::arm;

/// gate.head_own(1) on, (2) observe, + 4: the teleport's resets stay X4's; the cockpit head is this client's own
/// player's; 1 armed (lua_head_own).
pub fn head_own(lua: &mut Lua) -> i32 {
    let mode = lua.number(1);
    let known = [1.0, 2.0, 5.0, 6.0].contains(&mode);
    let ok = c_api::accept_ui() != 0 && known && arm(to_i32_c(mode));
    lua.push_flag(ok);
    1
}

/// gate.head_own_status(): the HEAD_OWN row as srow_done keeps it, nil when none (lua_head_own_status).
pub fn head_own_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; c_api::STATUS_BYTES];
    let n = c_api::status_done(&mut out);
    if n != 0 {
        lua.push_text(&out[..n]);
    } else {
        lua.push_nil();
    }
    1
}
