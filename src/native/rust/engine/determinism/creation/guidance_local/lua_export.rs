//! gate.guidance_local() and gate.guidance_local_status().
use x4::lua::Lua;

use super::c_api;
use super::session_arm::arm;
use super::status_write::status_write;

/// gate.guidance_local(): from the probe, right after gate.runtime_ids_local.
pub fn guidance_local(lua: &mut Lua) -> i32 {
    lua.push_flag(c_api::accept_ui() != 0 && arm());
    1
}

/// gate.guidance_local_status(): the GUIDANCE_LOCAL row, or nil.
pub fn guidance_local_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; 256];
    lua.push_status_row(c"guidance_local_status", &mut out, |row| {
        if c_api::accept_ui() != 0 {
            status_write(row);
            row.end()
        } else {
            0
        }
    });
    1
}
