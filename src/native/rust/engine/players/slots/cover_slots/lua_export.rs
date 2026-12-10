//! The Lua methods gate.cover_slots(), gate.cover_slots_status() and gate.cover_slots_look(k) (UI thread; nil
//! or 0 on another thread).
use x4::lua::Lua;
use x4::{Row, float, math};

use super::c_api::{self, PLAYER_SLOTS};
use super::status_write::{look, status};

/// The status row's buffer (C's `char out[512]`).
const STATUS_BYTES: usize = 512;
/// The look row's buffer (C's `char out[320]`).
const LOOK_BYTES: usize = 320;

/// gate.cover_slots(): arms the module before the snapshot load and the first frame; 1 armed (lua_cover_slots).
pub fn cover_slots(lua: &mut Lua) -> i32 {
    lua.push_flag(c_api::accept_ui() != 0 && c_api::arm() != 0);
    1
}

/// gate.cover_slots_status(): the COVER_SLOTS row, nil when it is empty or off the UI thread.
pub fn cover_slots_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; STATUS_BYTES];
    let n = if c_api::accept_ui() != 0 {
        let mut row = Row::begin(&mut out);
        status(&mut row);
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

/// gate.cover_slots_look(k): slot k's cover as the simulation holds it, nil for a slot outside 1..N, a row that
/// does not fit, or off the UI thread.
pub fn cover_slots_look(lua: &mut Lua) -> i32 {
    let slot = lua.number(1);
    let mut out = [0u8; LOOK_BYTES];
    let mut n = 0;
    if c_api::accept_ui() != 0
        && slot.is_finite()
        && slot >= 1.0
        && slot <= PLAYER_SLOTS as f64
        && math::floor(slot) == slot
    {
        let mut row = Row::begin(&mut out);
        look(float::to_u32_c(slot), &mut row);
        n = row.length();
    }
    if n > 0 && (n as usize) < LOOK_BYTES {
        lua.push_text(&out[..n as usize]);
    } else {
        lua.push_nil();
    }
    1
}
