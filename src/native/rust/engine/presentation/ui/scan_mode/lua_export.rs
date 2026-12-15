//! Lua: gate.scan_mode(1), gate.scan_mode_status(), gate.scan_start(), gate.scan_diag() (the probe, the replay core
//! and the bots; frame thread).
use x4::Row;
use x4::lua::Lua;

use super::c_api;
use super::diagnosis_write::diagnosis;
use super::hook_install::arm;
use super::scan_apply::scan_script;
use super::status_write::status;

/// gate.scan_mode(1): 1 armed (C: lua_scan_mode).
pub fn scan_mode(lua: &mut Lua) -> i32 {
    if !c_api::armed() {
        c_api::hud_want_c(i32::from(lua.number(2) == 1.0));
    }
    let armed = lua.number(1) == 1.0 && c_api::accept_ui() && arm();
    lua.push_flag(armed);
    1
}

/// gate.scan_mode_status(): the SCAN_MODE row (C: lua_scan_mode_status).
pub fn scan_mode_status(lua: &mut Lua) -> i32 {
    let mut text = [0u8; 2048];
    lua.push_status_row(c"scan_mode_status", &mut text, |row| {
        status(row);
        row.end()
    });
    1
}

/// gate.scan_start(): this client's player starts the scan of its target; 1 captured for the replay (C:
/// lua_scan_start).
pub fn scan_start(lua: &mut Lua) -> i32 {
    let started = c_api::accept_ui() && scan_script();
    lua.push_flag(started);
    1
}

/// gate.scan_diag(): what X4's can-scan test finds, as text; nil when empty or cut (C: lua_scan_diag).
pub fn scan_diag(lua: &mut Lua) -> i32 {
    let mut text = [0u8; 256];
    let length = if c_api::accept_ui() {
        let mut row = Row::begin(&mut text);
        diagnosis(&mut row);
        row.length()
    } else {
        0
    };
    if length > 0 && (length as usize) < text.len() {
        lua.push_text(&text[..length as usize]);
    } else {
        lua.push_nil();
    }
    1
}
