//! The Lua methods gate.faction_present(1), gate.faction_discover(1), gate.faction_present_status() and
//! gate.faction_present_open() (UI thread).
use x4::lua::Lua;

use super::c_api;
use super::presence_arm::arm;
use super::state::STATE;

/// gate.faction_discover(1): a player's own faction discovers the spaces its ship enters; after
/// gate.faction_present(1). 1 on (lua_faction_discover).
pub fn faction_discover(lua: &mut Lua) -> i32 {
    let on = lua.number(1) == 1.0 && c_api::accept_ui() != 0 && STATE.armed.is_set();
    if on {
        STATE.discover_on.set(true);
    }
    lua.push_flag(on);
    1
}

/// gate.faction_present(1): arms the module; 1 armed (lua_faction_present).
pub fn faction_present(lua: &mut Lua) -> i32 {
    let ok = lua.number(1) == 1.0 && c_api::accept_ui() != 0 && arm();
    lua.push_flag(ok);
    1
}

/// gate.faction_present_status(): the FACTION_PRESENT row as srow_done keeps it (lua_faction_present_status).
pub fn faction_present_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; c_api::STATUS_BYTES];
    let n = c_api::status_done(&mut out);
    lua.push_text(&out[..n]);
    1
}

/// gate.faction_present_open(): 1 while this client's own faction stands in the player faction's place
/// (lua_faction_present_open).
pub fn faction_present_open(lua: &mut Lua) -> i32 {
    lua.push_flag(c_api::open() != 0 && x4::os::thread_id() == c_api::ui_thread());
    1
}
