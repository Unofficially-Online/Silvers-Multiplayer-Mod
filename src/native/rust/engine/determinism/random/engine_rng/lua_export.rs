//! gate.engine_refresh_rng() and gate.engine_refresh_rng_status().
use x4::Row;
use x4::lua::Lua;

use super::c_api;
use super::session_arm::arm;
use super::status_write::status_write;

/// gate.engine_refresh_rng(): 1 armed (no frame-thread question first, as the C).
pub fn engine_refresh_rng(lua: &mut Lua) -> i32 {
    lua.push_flag(arm());
    1
}

/// gate.engine_refresh_rng_status(): the ENGINE_REFRESH_RNG row, then the engine events' fields
/// (determinism/scripts/engine_event.h), or nil (C's 1024-byte buffer).
pub fn engine_refresh_rng_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; 1024];
    let mut n = 0;
    if c_api::accept_ui() {
        let mut row = Row::begin(&mut out);
        status_write(&mut row);
        n = row.end();
    }
    if n > 0 {
        n += c_api::engine_event_status(&mut out[n as usize..]);
    }
    let n = c_api::status_done(&mut out, n);
    if n != 0 {
        lua.push_text(&out[..n as usize]);
    } else {
        lua.push_nil();
    }
    1
}
