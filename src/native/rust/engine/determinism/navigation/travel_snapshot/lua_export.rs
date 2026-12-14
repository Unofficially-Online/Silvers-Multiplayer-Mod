//! The UI's two travel snapshot methods.
use x4::lua::Lua;

use super::{c_api, sites_install, status_write};

/// Arm at boot and return the gate's numeric answer, including an identical rerun.
pub fn travel_snapshot(lua: &mut Lua) -> i32 {
    lua.push_number(f64::from(sites_install::arm()));
    1
}

/// Return the status row or nil through the gate's usual UI check.
pub fn travel_snapshot_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; 2560];
    lua.push_status_row(c"travel_snapshot_status", &mut out, |row| {
        if c_api::accept_ui() != 0 {
            status_write::write_status(row);
            row.end()
        } else {
            0
        }
    });
    1
}
