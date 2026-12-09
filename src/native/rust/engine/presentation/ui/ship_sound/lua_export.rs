//! Lua: gate.ship_sound_rng('split' | 'observe'), gate.ship_sound_rng_status() (the probe).
use x4::lua::Lua;

use super::c_api;
use super::hook_arm::arm;
use super::status_write::status;
use super::types::{MODE_OBSERVE, MODE_OFF, MODE_SPLIT};

/// gate.ship_sound_rng(mode): 1 armed (C: lua_ship_sound_rng).
pub fn ship_sound_rng(lua: &mut Lua) -> i32 {
    let mode = match lua.text(1) {
        Some(b"split") => MODE_SPLIT,
        Some(b"observe") => MODE_OBSERVE,
        _ => MODE_OFF,
    };
    lua.push_flag(mode != MODE_OFF && arm(mode));
    1
}

/// gate.ship_sound_rng_status(): the SHIP_SOUND_RNG row (C: lua_ship_sound_rng_status).
pub fn ship_sound_rng_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; 512];
    lua.push_status_row(c"ship_sound_rng_status", &mut out, |row| {
        if c_api::accept_ui() {
            status(row);
            row.end()
        } else {
            0
        }
    });
    1
}
