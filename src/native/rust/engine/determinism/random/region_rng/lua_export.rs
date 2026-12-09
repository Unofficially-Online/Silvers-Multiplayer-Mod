//! gate.region_rng(mode), gate.region_rng_status() and gate.region_rng_row(i).
use x4::Row;
use x4::float::{floor, to_u64_c};
use x4::lua::Lua;

use super::c_api;
use super::session_arm::arm;
use super::status_write::{row_cursor, row_write, status_write};
use super::types::{KEY, OBSERVE};

/// The largest Lua number below which every integer is exact (2^53).
const EXACT_LIMIT: f64 = 9_007_199_254_740_992.0;

/// gate.region_rng(mode): 1 keys every Region::Move, 0 observes (the same keys and rows, no write); other
/// values refuse.
pub fn region_rng(lua: &mut Lua) -> i32 {
    let mode = lua.number(1);
    let armed = (mode == 0.0 || mode == 1.0) && arm(if mode == 1.0 { KEY } else { OBSERVE });
    lua.push_number(if armed { 1.0 } else { 0.0 });
    1
}

/// gate.region_rng_status(): the REGION_RNG row, or nil.
pub fn region_rng_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; 1536];
    lua.push_status_row(c"region_rng_status", &mut out, |row| {
        if c_api::accept_ui() {
            status_write(row);
            row.end()
        } else {
            0
        }
    });
    1
}

/// gate.region_rng_row(i): pass row i, or nil.
pub fn region_rng_row(lua: &mut Lua) -> i32 {
    let index = lua.number(1);
    let mut out = [0u8; 512];
    let mut n = 0;
    if c_api::accept_ui() && index.is_finite() && (0.0..EXACT_LIMIT).contains(&index) && floor(index) == index
    {
        let index = to_u64_c(index);
        if let Some(cursor) = row_cursor(index) {
            let mut row = Row::begin(&mut out);
            n = row_write(index, cursor, &mut row);
        }
    }
    if n != 0 {
        lua.push_text(&out[..n as usize]);
    } else {
        lua.push_nil();
    }
    1
}
