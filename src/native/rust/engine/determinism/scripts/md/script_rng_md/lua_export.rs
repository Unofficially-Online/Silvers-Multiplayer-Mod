//! gate.md_timed_rng() and gate.md_timed_rng_status().
use x4::lua::Lua;

use super::c_api;
use super::checks_arm::arm;
use super::status_write::status_write;

/// gate.md_timed_rng(): arm before the load, after the script RNG (1 or 0).
pub fn md_timed_rng(lua: &mut Lua) -> i32 {
    lua.push_flag(arm());
    1
}

/// gate.md_timed_rng_status(): the MD_TIMED_RNG row, or nil.
pub fn md_timed_rng_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; 384];
    lua.push_status_row(c"md_timed_rng_status", &mut out, |row| {
        if c_api::accept_ui() != 0 {
            status_write(row);
            row.end()
        } else {
            0
        }
    });
    1
}
