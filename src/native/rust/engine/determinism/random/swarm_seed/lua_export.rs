//! gate.swarm_seed(1) and gate.swarm_seed_status().
use x4::lua::Lua;

use super::c_api;
use super::session_arm::arm;
use super::status_write::status_write;

/// gate.swarm_seed(1): the formation seed by the member's index.
pub fn swarm_seed(lua: &mut Lua) -> i32 {
    lua.push_flag(lua.number(1) == 1.0 && c_api::accept_ui() && arm());
    1
}

/// gate.swarm_seed_status(): the SWARM_SEED row (C pushes "" when the row is empty).
pub fn swarm_seed_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; 96];
    let n = c_api::status_done(&mut out, |row| {
        status_write(row);
        row.length()
    });
    lua.push_text(&out[..n.max(0) as usize]);
    1
}
