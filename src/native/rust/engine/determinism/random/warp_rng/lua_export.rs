//! gate.warp_rng(mode), gate.warp_rng_status() and gate.warp_rng_row(i).
use x4::Row;
use x4::float::{floor, to_u64_c};
use x4::lua::Lua;

use super::arm_install::arm;
use super::c_api;
use super::rows_write::{row_write, status_write};
use super::types::{OBSERVE, OFF, SPLIT};

/// The first double past the integers a Lua number holds exactly (2^53).
const EXACT_LIMIT: f64 = 9_007_199_254_740_992.0;

/// gate.warp_rng(mode): 'split' or 'observe' arms; 1 when armed (or already, the same mode), else 0.
pub fn warp_rng(lua: &mut Lua) -> i32 {
    let mode = match lua.text(1) {
        Some(b"split") => SPLIT,
        Some(b"observe") => OBSERVE,
        _ => OFF,
    };
    let armed = mode != OFF && arm(mode);
    lua.push_number(if armed { 1.0 } else { 0.0 });
    1
}

/// gate.warp_rng_status(): the WARP_RNG row, or nil.
pub fn warp_rng_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; 640];
    lua.push_status_row(c"warp_rng_status", &mut out, |row| {
        if c_api::accept_ui() {
            status_write(row);
            row.end()
        } else {
            0
        }
    });
    1
}

/// gate.warp_rng_row(i): row i, or nil (a watch row with its dumps is about 1450 characters).
pub fn warp_rng_row(lua: &mut Lua) -> i32 {
    let index = lua.number(1);
    let mut out = [0u8; 2048];
    let mut n = 0;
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
