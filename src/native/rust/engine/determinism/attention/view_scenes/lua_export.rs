//! The Lua methods gate.view_scenes_anchor and gate.view_scenes_arrival (C's view_scenes/view_scenes_lua.h).
use x4::lua::Lua;

use super::c_api;
use super::state::STATE;

/// view_scenes_anchor(mode), before the scenes are made: 'latch' (the default) or 'native'; answers whether the
/// mode is now the one asked for (C's lua_view_scenes_anchor).
pub fn view_scenes_anchor(lua: &mut Lua) -> i32 {
    let mode = match lua.text(1) {
        Some(b"latch") => 1,
        Some(b"native") => 0,
        _ => -1,
    };
    if mode >= 0 && c_api::accept_ui() != 0 && !STATE.created.is_set() {
        STATE.anchor_latch.set_raw(mode);
    }
    lua.push_flag(mode >= 0 && STATE.anchor_latch.raw() == mode);
    1
}

/// view_scenes_arrival(on), before the first tick: native_gate_teleport_arrival_scene (0 or 1); answers whether
/// the switch is now as asked (C's lua_view_scenes_arrival).
pub fn view_scenes_arrival(lua: &mut Lua) -> i32 {
    let on = lua.number(1);
    let valid = on == 0.0 || on == 1.0;
    if valid && c_api::accept_ui() != 0 && c_api::issued_tick() == 0 {
        STATE.arrival_on.set(on == 1.0);
    }
    lua.push_flag(valid && STATE.arrival_on.is_set() == (on == 1.0));
    1
}
