//! gate.actor_rng_all(), gate.actor_rng_rows(), gate.actor_rng_row(i) and gate.actor_rng_all_status().
use x4::Row;
use x4::float::{floor, to_u64_c};
use x4::lua::Lua;

use super::c_api;
use super::session_arm::{arm, rows_arm};
use super::status_write::{row_write, status_write};

/// The largest integer a Lua number holds exactly, plus one (2^53).
const EXACT_LIMIT: f64 = 9007199254740992.0;

/// gate.actor_rng_all(): arm the all-ship keying (native_gate_actor_rng_all).
pub fn actor_rng_all(lua: &mut Lua) -> i32 {
    let armed = arm();
    lua.push_flag(armed);
    1
}

/// gate.actor_rng_rows(): keep one row per keyed scope that drew.
pub fn actor_rng_rows(lua: &mut Lua) -> i32 {
    let ok = rows_arm();
    lua.push_flag(ok);
    1
}

/// gate.actor_rng_row(i): one scope row by absolute index, or nil.
pub fn actor_rng_row(lua: &mut Lua) -> i32 {
    let index = lua.number(1);
    let mut out = [0u8; 256];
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

/// gate.actor_rng_all_status(): the ACTOR_RNG_ALL row.
pub fn actor_rng_all_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; 3072];
    lua.push_status_row(c"actor_rng_all_status", &mut out, |row| {
        if c_api::accept_ui() {
            status_write(row);
            row.end()
        } else {
            0
        }
    });
    1
}
