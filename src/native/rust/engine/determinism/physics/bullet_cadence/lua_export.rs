//! The Lua methods gate.bullet_cadence(mode) and gate.bullet_cadence_status() (C's
//! lua/bullet_cadence_lua.h).
use x4::lua::Lua;
use x4::{CText, Row};

use super::types::mode;
use super::{c_api, module_arm, status_write};

/// Bytes of the status buffer (C's char out[768]).
const STATUS_BYTES: usize = 768;

/// gate.bullet_cadence(mode): 'every' or 'observe' arms; 1 armed (C's lua_bullet_cadence; no UI check, as C).
pub fn bullet_cadence(lua: &mut Lua) -> i32 {
    let wanted = match lua.text(1) {
        Some(b"every") => mode::EVERY,
        Some(b"observe") => mode::OBSERVE,
        _ => mode::OFF,
    };
    lua.push_flag(wanted != mode::OFF && module_arm::module_arm(wanted));
    1
}

/// gate.bullet_cadence_status(): the BULLET_CADENCE row, nil when there is none (C's lua_bullet_cadence_status).
pub fn bullet_cadence_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; STATUS_BYTES];
    let answer = if c_api::accept_ui() != 0 {
        let mut row = Row::begin(&mut out);
        status_write::status_write(&mut row)
    } else {
        0
    };
    let n = c_api::status_done(CText::of(c"bullet_cadence_status"), &mut out, answer);
    if n != 0 {
        lua.push_text(&out[..n as usize]);
    } else {
        lua.push_nil();
    }
    1
}
