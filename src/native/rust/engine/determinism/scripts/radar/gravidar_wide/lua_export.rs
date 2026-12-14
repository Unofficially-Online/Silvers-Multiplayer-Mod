//! Configure the wide mode, complete its status row and control the plan cache.
use x4::lua::Lua;

use super::c_api as c;
use super::types::{SORT, WIDE};
use super::{plans_cache, site_install, status_write};

/// Only a missing string defaults to wide. Both mode names must match all four bytes.
pub fn arm(lua: &mut Lua) -> i32 {
    let ok = match lua.text(1) {
        None | Some(b"wide") => site_install::arm(WIDE, c::gated() != 0),
        Some(b"sort") => site_install::arm(SORT, c::gated() != 0),
        _ => false,
    };
    lua.push_flag(ok);
    1
}

/// gate.gravidar_wide_status returns the completed row or nil.
pub fn status(lua: &mut Lua) -> i32 {
    lua.push_status_row(c"gravidar_wide_status", &mut [0; 768], |row| {
        if c::accept_ui() == 0 {
            return 0;
        }
        status_write::status(row, status_write::longest());
        row.end()
    });
    1
}

/// Even a repeated valid setting flushes every cached plan.
pub fn plans(lua: &mut Lua) -> i32 {
    let value = lua.number(1);
    let ok = c::accept_ui() != 0 && (value == 0.0 || value == 1.0);
    if ok {
        c::plan_on.set(i32::from(value == 1.0));
        plans_cache::flush();
    }
    lua.push_flag(ok);
    1
}
