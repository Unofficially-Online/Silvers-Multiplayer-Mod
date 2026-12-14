//! The Lua methods gate.fpc_base and gate.fpc_base_status (UI thread; players/camera/lua/fpc_base_lua.h).
use x4::float::to_i32_c;
use x4::lua::Lua;

use super::c_api;
use super::hook_install::arm;

/// gate.fpc_base(1) on, (2) observe: a seated player's eye base is its seat on every client; 1 armed
/// (lua_fpc_base).
pub fn fpc_base(lua: &mut Lua) -> i32 {
    let mode = lua.number(1);
    let ok = c_api::accept_ui() != 0 && (mode == 1.0 || mode == 2.0) && arm(to_i32_c(mode));
    lua.push_flag(ok);
    1
}

/// gate.fpc_base_status(): the FPC_BASE row as srow_done keeps it, nil when none (lua_fpc_base_status).
pub fn fpc_base_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; c_api::STATUS_BYTES];
    let n = c_api::status_done(&mut out);
    if n != 0 {
        lua.push_text(&out[..n]);
    } else {
        lua.push_nil();
    }
    1
}
