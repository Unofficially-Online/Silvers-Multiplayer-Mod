//! gate.macro_arena(), gate.macro_arena_status() and gate.macro_arena_row(i).
use x4::Row;
use x4::float::{floor, to_u64_c};
use x4::lua::Lua;

use super::audits_compute::on_drain;
use super::c_api;
use super::status_write::{row_write, status_write};

/// The largest Lua number below which every integer is exact (2^53).
const EXACT_LIMIT: f64 = 9_007_199_254_740_992.0;

/// gate.macro_arena(): arm before the load, from the probe (C's ma_arm's answer as a number).
pub fn macro_arena(lua: &mut Lua) -> i32 {
    lua.push_number(f64::from(c_api::arm()));
    1
}

/// gate.macro_arena_status(): the MACRO_ARENA row, or nil.
pub fn macro_arena_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; 512];
    let n = if c_api::accept_ui() {
        let mut row = Row::begin(&mut out);
        status_write(&mut row);
        row.end()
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

/// gate.macro_arena_row(i): the audit first (on the thread that creates macros), then ring row i, or nil.
pub fn macro_arena_row(lua: &mut Lua) -> i32 {
    let index = lua.number(1);
    let mut out = [0u8; 256];
    let mut n = 0;
    if c_api::accept_ui() {
        on_drain();
    }
    if c_api::accept_ui() && index.is_finite() && (0.0..EXACT_LIMIT).contains(&index) && floor(index) == index
    {
        let mut row = Row::begin(&mut out);
        n = row_write(to_u64_c(index), &mut row);
    }
    if n != 0 {
        lua.push_text(&out[..n as usize]);
    } else {
        lua.push_nil();
    }
    1
}
