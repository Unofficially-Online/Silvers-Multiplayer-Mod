//! The Lua methods: gate.turret_assist (arming) and gate.turret_assist_status (the row's fields).
use x4::lua::Lua;

use super::c_api;
use super::site_install;
use super::status_write;
use super::types::STATUS_TEXT_BYTES;

/// gate.turret_assist(): 1 armed.
pub fn turret_assist(lua: &mut Lua) -> i32 {
    let armed = c_api::accept_ui() != 0 && site_install::arm();
    lua.push_flag(armed);
    1
}

/// gate.turret_assist_status(): the fields, nil when they do not fit.
pub fn turret_assist_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; STATUS_TEXT_BYTES];
    let n = if c_api::accept_ui() != 0 { status_write::status(&mut out) } else { 0 };
    if n != 0 {
        lua.push_text(&out[..n as usize]);
    } else {
        lua.push_nil();
    }
    1
}
