//! The Lua methods gate.render_rng_split and gate.render_rng_split_status (UI thread; lua/render_rng_lua.h).
use x4::lua::Lua;

use super::c_api;
use super::session_arm::arm;
use super::status_write::status;
use super::types::{Mode, STATUS_BYTES};

/// gate.render_rng_split('split' | 'observe'): 1 when armed (lua_render_rng_split).
pub fn render_rng_split(lua: &mut Lua) -> i32 {
    let mode = match lua.text(1) {
        Some(b"split") => Mode::SPLIT,
        Some(b"observe") => Mode::OBSERVE,
        _ => Mode::OFF,
    };
    let armed = mode != Mode::OFF && arm(mode.value());
    lua.push_flag(armed);
    1
}

/// gate.render_rng_split_status(): the RENDER_RNG_SPLIT row as srow_done keeps it, nil when none.
pub fn render_rng_split_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; STATUS_BYTES];
    lua.push_status_row(c"render_rng_split_status", &mut out, |row| {
        if c_api::accept_ui() == 0 {
            return 0;
        }
        status(row);
        row.end()
    });
    1
}
