//! The Lua methods: gate.find_order(mode), gate.find_order_status(), gate.find_order_row(index).
use x4::lua::Lua;
use x4::{Row, float, math};

use super::c_api;
use super::rows_write::{read_cursor, write_row, write_status};
use super::sites_arm::arm;
use super::types::mode;

/// Highest row index a Lua number can name exactly (2^53).
const INDEX_LIMIT: f64 = 9_007_199_254_740_992.0;
/// Bytes of a row's text buffer (C's `char out[1024]`).
const OUT_BYTES: usize = 1024;

/// gate.find_order(mode): arms observe (1) or sort (2) before load; 1 when armed.
pub fn find_order(lua: &mut Lua) -> i32 {
    let requested = lua.number(1);
    let known = math::isfinite(requested)
        && (requested == f64::from(mode::OBSERVE) || requested == f64::from(mode::SORT));
    let armed = known && arm(float::to_i32_c(requested));
    lua.push_number(if armed { 1.0 } else { 0.0 });
    1
}

/// gate.find_order_status(): the FIND_ORDER status row, nil outside the UI's turn.
pub fn find_order_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; OUT_BYTES];
    lua.push_status_row(c"find_order_status", &mut out, |row| {
        if c_api::accept_ui() { write_status(row) } else { 0 }
    });
    1
}

/// gate.find_order_row(index): one census row; nil past the end.
pub fn find_order_row(lua: &mut Lua) -> i32 {
    let index = lua.number(1);
    let mut out = [0u8; OUT_BYTES];
    let mut length = 0;
    if c_api::accept_ui()
        && math::isfinite(index)
        && (0.0..INDEX_LIMIT).contains(&index)
        && float::floor(index) == index
    {
        let index = float::to_u64_c(index);
        let cursor = read_cursor();
        if (index as i64) < cursor {
            length = write_row(&mut Row::begin(&mut out), index, cursor);
        }
    }
    if length != 0 {
        lua.push_text(&out[..length as usize]);
    } else {
        lua.push_nil();
    }
    1
}
