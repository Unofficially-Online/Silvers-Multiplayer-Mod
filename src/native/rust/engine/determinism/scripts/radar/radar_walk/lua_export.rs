//! gate.radar_walk(1 on | 2 check | 3 lean | 4 lean_check) arms it before the first step; gate.radar_walk_status() reads it.
use x4::float::to_i32_c;
use x4::gate;
use x4::lua::Lua;

use super::c_api;
use super::status_write::status_write;

/// gate.radar_walk(mode): 1 when armed (the kept C part's arming, UI thread only).
pub fn radar_walk(lua: &mut Lua) -> i32 {
    let m = lua.number(1);
    let valid = matches!(m, 1.0 | 2.0 | 3.0 | 4.0);
    lua.push_flag(gate::accept_frame_thread() && valid && c_api::arm(to_i32_c(m)));
    1
}

/// gate.radar_walk_status(): the RADAR_WALK row, or nil (any thread, as C).
pub fn radar_walk_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; 512];
    lua.push_status_row(c"radar_walk_status", &mut out, |row| {
        status_write(row);
        row.end()
    });
    1
}
