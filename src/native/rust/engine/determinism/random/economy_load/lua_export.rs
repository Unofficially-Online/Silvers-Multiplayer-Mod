//! gate.economy_load_rng() and gate.economy_load_rng_status().
use x4::lua::Lua;

use super::c_api;
use super::session_arm::arm;
use super::status_write::status_write;

/// gate.economy_load_rng(): 1 armed (no frame-thread question first, as the C).
pub fn economy_load_rng(lua: &mut Lua) -> i32 {
    lua.push_flag(arm());
    1
}

/// gate.economy_load_rng_status(): the row through C's srow_done (384 bytes), or nil.
pub fn economy_load_rng_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; 384];
    let n = c_api::status_done(&mut out, |row| {
        if !c_api::accept_ui() {
            return 0;
        }
        status_write(row);
        row.end()
    });
    if n != 0 {
        lua.push_text(&out[..n as usize]);
    } else {
        lua.push_nil();
    }
    1
}
