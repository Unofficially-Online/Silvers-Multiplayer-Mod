//! The gate.* methods of timed sweep (C: determinism/scripts/lua/timed_sweep_lua.h).
use x4::Row;
use x4::float::{to_i32_c, to_u64_c};
use x4::lua::Lua;

use super::c_api;
use super::status_write::{row_text, status};

/// Bytes of the status row's buffer.
const STATUS_BYTES: usize = 384;
/// Bytes of one observed row's buffer.
const ROW_BYTES: usize = 256;

/// gate.timed_sweep(1 on | 2 observe): arms it before the first tick, on the frame thread; 1 armed.
pub fn timed_sweep(lua: &mut Lua) -> i32 {
    let mode = lua.number(1);
    let armed = c_api::accept_ui() != 0 && (mode == 1.0 || mode == 2.0) && c_api::arm(to_i32_c(mode)) != 0;
    lua.push_flag(armed);
    1
}

/// gate.timed_sweep_status(): the module's status row, or nil.
pub fn timed_sweep_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; STATUS_BYTES];
    lua.push_status_row(c"timed_sweep_status", &mut out, |row| {
        if c_api::accept_ui() != 0 {
            status(row);
            row.end()
        } else {
            0
        }
    });
    1
}

/// gate.timed_sweep_row(i): the row of index i, nil past the last (older ones evicted).
pub fn timed_sweep_row(lua: &mut Lua) -> i32 {
    let index = lua.number(1);
    let mut out = [0u8; ROW_BYTES];
    let n = if index >= 0.0 {
        let mut row = Row::begin(&mut out);
        row_text(to_u64_c(index), &mut row)
    } else {
        0
    };
    if n != 0 {
        lua.push_text(&out[..n as usize]);
    } else {
        lua.push_nil();
    }
    1
}
