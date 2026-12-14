//! The gate.contact_orient Lua methods (UI thread): arming and the status row (C: contact_orient_lua.h).
use x4::lua::Lua;

use super::c_api;
use super::hook_arm::arm;
use super::status_write::write_status;
use super::types::{OBSERVE, OFF, ON, REVERSE};

/// gate.contact_orient(mode): 'on', 'observe' or 'reverse'; 1 armed, 0 refused.
pub fn contact_orient(lua: &mut Lua) -> i32 {
    let mode = match lua.text(1) {
        Some(b"on") => ON,
        Some(b"observe") => OBSERVE,
        Some(b"reverse") => REVERSE,
        _ => OFF,
    };
    let armed = mode != OFF && arm(mode);
    lua.push_flag(armed);
    1
}

/// gate.contact_orient_status(): the CONTACT_ORIENT row, or nil.
pub fn contact_orient_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; 1536];
    lua.push_status_row(c"contact_orient_status", &mut out, |row| {
        if c_api::accept_ui() != 0 {
            write_status(row);
            row.end()
        } else {
            0
        }
    });
    1
}
