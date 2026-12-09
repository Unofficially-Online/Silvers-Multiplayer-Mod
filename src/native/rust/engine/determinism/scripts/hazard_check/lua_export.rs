//! The gate.* methods of hazard check (C: determinism/scripts/lua/hazard_check_lua.h).
use x4::lua::Lua;

use super::c_api;
use super::hooks_arm::arm;
use super::status_write::{lists_write, status};

/// Bytes of the status row's buffer.
const STATUS_BYTES: usize = 1024;

/// gate.hazard_check(): puts every client's hazard check and its click on the tick grid; 1 armed.
pub fn hazard_check(lua: &mut Lua) -> i32 {
    let armed = arm();
    lua.push_flag(armed);
    1
}

/// gate.hazard_check_status(): the HAZARD_CHECK row, or nil.
pub fn hazard_check_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; STATUS_BYTES];
    lua.push_status_row(c"hazard_check_status", &mut out, |row| {
        if c_api::accept_ui() == 0 {
            return 0;
        }
        match lists_write() {
            Some(lists) => {
                status(row, &lists);
                row.end()
            }
            None => 0,
        }
    });
    1
}
