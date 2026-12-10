//! gate.build_rng() and gate.build_rng_status().
use x4::Row;
use x4::lua::Lua;

use super::c_api;
use super::session_arm::arm;
use super::status_write::status_write;

/// gate.build_rng(): 1 armed (no frame-thread question first, as the C).
pub fn build_rng(lua: &mut Lua) -> i32 {
    lua.push_flag(arm());
    1
}

/// gate.build_rng_status(): the BUILD_RNG row, or nil (C's 256-byte buffer).
pub fn build_rng_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; 256];
    let mut n = 0;
    if c_api::accept_ui() {
        let mut row = Row::begin(&mut out);
        status_write(&mut row);
        n = row.end();
    }
    if n != 0 {
        lua.push_text(&out[..n as usize]);
    } else {
        lua.push_nil();
    }
    1
}
