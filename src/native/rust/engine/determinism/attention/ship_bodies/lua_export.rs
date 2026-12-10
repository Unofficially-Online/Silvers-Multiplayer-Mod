//! Lua: gate.ship_bodies and gate.ship_bodies_status (C's lua/ship_bodies_lua.h).
use x4::Row;
use x4::lua::Lua;

use super::{c_api, sites_install, status_write};

/// gate.ship_bodies(): arm before the snapshot load; 1 armed.
pub fn ship_bodies(lua: &mut Lua) -> i32 {
    lua.push_flag(c_api::accept_ui() != 0 && sites_install::arm());
    1
}

/// gate.ship_bodies_status(): the SHIP_BODIES row, or nil (no srow_done, as in C).
pub fn ship_bodies_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; 256];
    let length = if c_api::accept_ui() != 0 {
        let mut row = Row::begin(&mut out);
        status_write::status_write(&mut row);
        row.end()
    } else {
        0
    };
    if length > 0 {
        lua.push_text(&out[..length as usize]);
    } else {
        lua.push_nil();
    }
    1
}
