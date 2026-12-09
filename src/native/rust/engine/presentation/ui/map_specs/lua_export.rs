//! Lua: gate.map_specs(1 block | 2 observe), gate.map_specs_status() (the probe, frame thread).
use x4::lua::Lua;

use super::c_api;
use super::status_write::status;

/// gate.map_specs(mode): 1 armed in that mode (C: lua_map_specs).
pub fn map_specs(lua: &mut Lua) -> i32 {
    let mode = lua.number(1);
    let armed = c_api::accept_ui() && (mode == 1.0 || mode == 2.0) && c_api::arm(x4::float::to_i32_c(mode));
    lua.push_flag(armed);
    1
}

/// gate.map_specs_status(): the MAP_SPECS row (C: lua_map_specs_status).
pub fn map_specs_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; 1280];
    lua.push_status_row(c"map_specs_status", &mut out, |row| {
        if c_api::accept_ui() {
            status(row);
            row.end()
        } else {
            0
        }
    });
    1
}
