//! The Lua methods gate.weapon_fire_rng() and gate.weapon_fire_rng_status() (C's lua/weapon_fire_lua.h).
use x4::lua::Lua;
use x4::{CText, Row, gate};

use super::{c_api, entries_install, status_write};

/// Bytes of the status buffer (C's char out[1024]).
const STATUS_BYTES: usize = 1024;

/// gate.weapon_fire_rng(): 1 armed (C's lua_weapon_fire_rng; no UI check, as C).
pub fn weapon_fire_rng(lua: &mut Lua) -> i32 {
    lua.push_flag(entries_install::module_arm());
    1
}

/// gate.weapon_fire_rng_status(): the WEAPON_FIRE_RNG row, nil when there is none (C's
/// lua_weapon_fire_rng_status).
pub fn weapon_fire_rng_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; STATUS_BYTES];
    let answer = if gate::accept_frame_thread() {
        let mut row = Row::begin(&mut out);
        status_write::status_write(&mut row)
    } else {
        0
    };
    let n = c_api::status_done(CText::of(c"weapon_fire_rng_status"), &mut out, answer);
    if n != 0 {
        lua.push_text(&out[..n as usize]);
    } else {
        lua.push_nil();
    }
    1
}
