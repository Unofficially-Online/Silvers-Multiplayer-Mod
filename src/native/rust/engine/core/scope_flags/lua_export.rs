//! Select the scope mode and report its counters.
use x4::lua::Lua;

use super::types::{ON, VERIFY};
use super::{c_api, hooks_install, status_write};

/// Modes 5 and 6 request the extra answer while a cache build is in progress.
pub fn configure(lua: &mut Lua) -> i32 {
    let input = lua.number(1);
    let active = input == 5.0 || input == 6.0;
    let mode = if active { input - 4.0 } else { input };
    let ok = c_api::accept_ui() != 0
        && match mode {
            1.0 => hooks_install::arm(ON),
            2.0 => hooks_install::arm(VERIFY),
            _ => false,
        };
    if ok {
        c_api::active.set(i32::from(active));
    }
    lua.push_flag(ok);
    1
}

/// Pass the row through the gate's normal status completion check.
pub fn status(lua: &mut Lua) -> i32 {
    lua.push_status_row(c"scope_flags_status", &mut [0; 768], status_write::write);
    1
}
