//! gate.turret_boot() and gate.turret_boot_status().
use x4::Row;
use x4::lua::Lua;

use super::c_api;
use super::session_arm::arm;
use super::status_write::status_write;

/// gate.turret_boot(): before the load; 1 armed.
pub fn turret_boot(lua: &mut Lua) -> i32 {
    lua.push_flag(c_api::accept_ui() && arm());
    1
}

/// gate.turret_boot_status(): the TURRET_BOOT row, or nil (C's 256-byte buffer).
pub fn turret_boot_status(lua: &mut Lua) -> i32 {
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
