//! Lua: gate.hud_weapons(), gate.hud_weapons_status() (the probe, UI thread).
use x4::lua::Lua;

use super::c_api;
use super::hook_arm::arm;
use super::status_write::status;

/// gate.hud_weapons(): 1 armed (C: lua_hud_weapons).
pub fn hud_weapons(lua: &mut Lua) -> i32 {
    lua.push_flag(c_api::accept_ui() && arm());
    1
}

/// gate.hud_weapons_status(): the HUD_WEAPONS_STATUS row (C: lua_hud_weapons_status).
pub fn hud_weapons_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; 1536];
    lua.push_status_row(c"hud_weapons_status", &mut out, |row| {
        if c_api::accept_ui() {
            status(row);
            row.end()
        } else {
            0
        }
    });
    1
}
