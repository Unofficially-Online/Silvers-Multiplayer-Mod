//! The gate.path_budget Lua methods (UI thread): arming and the status row (C: lua/path_budget_lua.h).
use x4::float::to_u32_c;
use x4::lua::Lua;
use x4::math::floor;

use super::block_arm::arm;
use super::c_api;
use super::status_write::write_status;
use super::types::MAX;

/// The status method's buffer (C's `char out[160]`).
const OUT: usize = 160;

/// gate.path_budget(N): N full agent updates per batch and pass (a whole number 1..MAX); 1 armed.
pub fn path_budget(lua: &mut Lua) -> i32 {
    let n = lua.number(1);
    let armed = n.is_finite() && n >= 1.0 && n <= f64::from(MAX) && floor(n) == n && arm(to_u32_c(n));
    lua.push_flag(armed);
    1
}

/// gate.path_budget_status(): the PATH_BUDGET row, or nil.
pub fn path_budget_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; OUT];
    lua.push_status_row(c"path_budget_status", &mut out, |row| {
        if c_api::accept_ui() != 0 {
            write_status(row);
            row.end()
        } else {
            0
        }
    });
    1
}
