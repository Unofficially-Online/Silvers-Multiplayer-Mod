//! The Lua methods gate.boot_hold and gate.boot_hold_status (C's session/lua/boot_hold_lua.h).
use x4::lua::Lua;
use x4::{CText, Row};

use super::types::STATUS_BYTES;
use super::{c_api, call_install, status_write};

/// gate.boot_hold(): the arm's answer as a number (C's lua_boot_hold).
pub fn boot_hold(lua: &mut Lua) -> i32 {
    lua.push_number(f64::from(i32::from(call_install::arm())));
    1
}

/// gate.boot_hold_status(): its row, nil when there is none (C's lua_boot_hold_status).
pub fn boot_hold_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; STATUS_BYTES];
    let answer = if c_api::accept_ui() != 0 {
        let mut row = Row::begin(&mut out);
        status_write::status(&mut row, STATUS_BYTES)
    } else {
        0
    };
    let n = c_api::status_done(CText::of(c"boot_hold_status"), &mut out, answer);
    if n != 0 {
        lua.push_text(&out[..n as usize]);
    } else {
        lua.push_nil();
    }
    1
}
