//! The gate.* methods of path determinism (C: determinism/navigation/lua/path_determinism_lua.h).
use x4::float::to_u32_c;
use x4::lua::Lua;
use x4::math::{floor, isfinite};

use super::c_api;
use super::status_write::status;
use super::walk_arm::{arm, early_arm, fast_arm, restamp_arm};

/// Bytes of the status row's buffer.
const STATUS_BYTES: usize = 3200;

/// gate.path_determinism(mask): bit 1 the walk, bit 2 the pass's clock budget lifted; 1 armed.
pub fn path_determinism(lua: &mut Lua) -> i32 {
    let mask = lua.number(1);
    let armed = isfinite(mask) && (1.0..=3.0).contains(&mask) && floor(mask) == mask && arm(to_u32_c(mask));
    lua.push_flag(armed);
    1
}

/// gate.path_determinism_restamp(): native_gate_nav_walk_stamp, after the walk is armed.
pub fn path_determinism_restamp(lua: &mut Lua) -> i32 {
    let armed = restamp_arm();
    lua.push_flag(armed);
    1
}

/// gate.path_determinism_fast(mode): native_gate_path_det_fast, 1 on or 2 check.
pub fn path_determinism_fast(lua: &mut Lua) -> i32 {
    let mode = lua.number(1);
    let armed = isfinite(mode) && (mode == 1.0 || mode == 2.0) && fast_arm(to_u32_c(mode));
    lua.push_flag(armed);
    1
}

/// gate.path_determinism_early(every, count): native_gate_nav_early_read, a test's early reader.
pub fn path_determinism_early(lua: &mut Lua) -> i32 {
    let every = lua.number(1);
    let count = lua.number(2);
    let armed = isfinite(every)
        && isfinite(count)
        && every >= 1.0
        && count >= 1.0
        && every <= 100_000.0
        && count <= 64.0
        && floor(every) == every
        && floor(count) == count
        && early_arm(to_u32_c(every), to_u32_c(count));
    lua.push_flag(armed);
    1
}

/// gate.path_determinism_status(): the PATH_DETERMINISM row, or nil.
pub fn path_determinism_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; STATUS_BYTES];
    lua.push_status_row(c"path_determinism_status", &mut out, |row| {
        if c_api::accept_ui() != 0 {
            status(row);
            row.end()
        } else {
            0
        }
    });
    1
}
