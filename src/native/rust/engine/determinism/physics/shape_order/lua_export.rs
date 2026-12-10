//! The gate.shape_order* Lua methods (UI thread): arming, keep, the status row and the moved children's rows
//! (C: shape_order_lua.h).
use x4::Row;
use x4::float::to_u64_c;
use x4::lua::Lua;
use x4::math::{floor, isfinite};

use super::c_api;
use super::hook_arm::arm;
use super::keep_set::set_keep;
use super::status_write::{write_move_row, write_status};
use super::types::{OFF, PLACE, SYNC, WAIT};

/// The largest whole number Lua holds exactly, plus one (2^53).
const LUA_WHOLE: f64 = 9007199254740992.0;

/// gate.shape_order(mode): mode 'place' (the switch's true), 'wait' or 'sync'; 1 armed, else 0.
pub fn shape_order(lua: &mut Lua) -> i32 {
    let mode = match lua.text(1) {
        Some(b"place") => PLACE,
        Some(b"wait") => WAIT,
        Some(b"sync") => SYNC,
        _ => OFF,
    };
    let armed = mode != OFF && arm(mode);
    lua.push_flag(armed);
    1
}

/// gate.shape_keep(on): native_gate_shape_keep; 1 set.
pub fn shape_keep(lua: &mut Lua) -> i32 {
    let on = lua.number(1);
    let set = c_api::accept_ui() != 0 && set_keep(on != 0.0);
    lua.push_flag(set);
    1
}

/// gate.shape_order_status(): the SHAPE_ORDER row, or nil.
pub fn shape_order_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; 1536];
    lua.push_status_row(c"shape_order_status", &mut out, |row| {
        if c_api::accept_ui() != 0 {
            write_status(row);
            row.end()
        } else {
            0
        }
    });
    1
}

// C's range test kept as written.
#[allow(clippy::manual_range_contains)]
/// gate.shape_order_row(i): row i of the moved children, or nil.
pub fn shape_order_row(lua: &mut Lua) -> i32 {
    let index = lua.number(1);
    let mut out = [0u8; 160];
    let mut n = 0;
    if c_api::accept_ui() != 0
        && isfinite(index)
        && index >= 0.0
        && index < LUA_WHOLE
        && floor(index) == index
    {
        let mut row = Row::begin(&mut out);
        n = write_move_row(to_u64_c(index), &mut row);
    }
    if n != 0 {
        lua.push_text(&out[..n as usize]);
    } else {
        lua.push_nil();
    }
    1
}
