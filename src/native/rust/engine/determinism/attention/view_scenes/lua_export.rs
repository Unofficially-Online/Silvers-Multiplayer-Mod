//! The Lua method gate.view_scenes_anchor (C's view_scenes/view_scenes_lua.h).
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
