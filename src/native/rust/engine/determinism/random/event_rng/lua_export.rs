//! gate.event_rng(mode, from, to), gate.event_rng_status() and gate.event_rng_row(i).
use x4::Row;
use x4::float::{floor, to_u64_c};
use x4::lua::Lua;

use super::c_api;
use super::rows_log::window_set;
use super::session_arm::arm;
use super::status_write::{row_write, status_write};
use super::types::Mode;

/// The largest integer a Lua number holds exactly, plus one (2^53).
const EXACT_LIMIT: f64 = 9007199254740992.0;

/// gate.event_rng(mode, from, to): 'key' or 'observe', an optional tick window; after event_order arms.
pub fn event_rng(lua: &mut Lua) -> i32 {
    let mode = match lua.text(1) {
        Some(b"key") => Mode::KEY.value(),
        Some(b"observe") => Mode::OBSERVE.value(),
        _ => -1,
    };
    let from = lua.number(2);
    let to = lua.number(3);
    let mut window = true;
    if from.is_finite() && to.is_finite() && to > 0.0 {
        window = from >= 1.0
            && to >= from
            && to < EXACT_LIMIT
            && floor(from) == from
            && floor(to) == to
            && window_set(to_u64_c(from), to_u64_c(to));
    }
    let armed =
        mode > 0 && window && arm(Mode(mode), c_api::event_order_armed() && c_api::event_order_installed());
    lua.push_flag(armed);
    1
}

/// gate.event_rng_status(): the EVENT_RNG row.
pub fn event_rng_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; 768];
    lua.push_status_row(c"event_rng_status", &mut out, |row| {
        if c_api::accept_ui() {
            status_write(row);
            row.end()
        } else {
            0
        }
    });
    1
}

/// gate.event_rng_row(i): one delivery row by absolute index, or nil.
pub fn event_rng_row(lua: &mut Lua) -> i32 {
    let index = lua.number(1);
    let mut out = [0u8; 320];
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
