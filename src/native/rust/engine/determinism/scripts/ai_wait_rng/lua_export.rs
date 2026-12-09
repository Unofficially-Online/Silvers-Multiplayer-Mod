//! gate.ai_wait_rng(), gate.ai_wait_rng_status() and gate.ai_wait_rng_row(index).
use x4::Row;
use x4::float::{floor, to_u64_c};
use x4::lua::Lua;

use super::c_api;
use super::session_arm::arm;
use super::status_write::{cursor_read, row_write, status_write};

/// The largest Lua number below which every integer is exact (2^53).
const EXACT_LIMIT: f64 = 9_007_199_254_740_992.0;

/// gate.ai_wait_rng(): arm before the load (1 or 0).
pub fn ai_wait_rng(lua: &mut Lua) -> i32 {
    lua.push_flag(arm());
    1
}

/// gate.ai_wait_rng_status(): the AI_WAIT_RNG row, or nil.
pub fn ai_wait_rng_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; 1024];
    lua.push_status_row(c"ai_wait_rng_status", &mut out, |row| {
        if c_api::accept_ui() {
            status_write(row);
            row.end()
        } else {
            0
        }
    });
    1
}

/// gate.ai_wait_rng_row(i): the census row of keyed restore i, or nil.
pub fn ai_wait_rng_row(lua: &mut Lua) -> i32 {
    let index = lua.number(1);
    let mut out = [0u8; 512];
    let mut n = 0;
    if c_api::accept_ui() && index.is_finite() && (0.0..EXACT_LIMIT).contains(&index) && floor(index) == index
    {
        let index = to_u64_c(index);
        let cursor = cursor_read();
        if (index as i64) < cursor {
            let mut row = Row::begin(&mut out);
            row_write(index, cursor, &mut row);
            n = row.end();
        }
    }
    if n != 0 {
        lua.push_text(&out[..n as usize]);
    } else {
        lua.push_nil();
    }
    1
}
