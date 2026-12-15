//! gate.move_rng(1), gate.move_rng_rows(), gate.move_rng_row(i), gate.body_clock(1), gate.body_clock_rows(),
//! gate.body_clock_observe(1), gate.body_clock_row(i), gate.move_rng_status().
use x4::float::{floor, to_u64_c};
use x4::lua::Lua;
use x4::{Ordering, Row};

use super::c_api;
use super::session_arm::{clock_arm, move_rows_arm, moves_arm};
use super::state::STATE;
use super::status_write::{clock_row_write, move_row_write, status_write};

/// The largest integer a Lua number holds exactly (2^53).
const EXACT_LIMIT: f64 = 9007199254740992.0;

/// Push one row by the index in argument 1, or nil (C's two row methods).
fn row_push(lua: &mut Lua, write: fn(u64, &mut Row<'_>) -> i32) {
    let index = lua.number(1);
    let mut out = [0u8; 256];
    let mut n = 0;
    if c_api::accept_ui() && index.is_finite() && (0.0..EXACT_LIMIT).contains(&index) && floor(index) == index
    {
        let mut row = Row::begin(&mut out);
        n = write(to_u64_c(index), &mut row);
    }
    if n != 0 {
        lua.push_text(&out[..n as usize]);
    } else {
        lua.push_nil();
    }
}

/// gate.move_rng(1): the station people's and the signal leaks' Moves on their own word.
pub fn move_rng(lua: &mut Lua) -> i32 {
    let on = lua.number(1);
    lua.push_flag(c_api::accept_ui() && on == 1.0 && moves_arm());
    1
}

/// gate.move_rng_rows(): MOVE_RNG_ROW per Move that drew.
pub fn move_rng_rows(lua: &mut Lua) -> i32 {
    lua.push_flag(c_api::accept_ui() && move_rows_arm());
    1
}

/// gate.move_rng_row(i): one Move row, or nil.
pub fn move_rng_row(lua: &mut Lua) -> i32 {
    row_push(lua, move_row_write);
    1
}

/// gate.body_clock_rows(): BODY_CLOCK_ROW per answer.
pub fn body_clock_rows(lua: &mut Lua) -> i32 {
    lua.push_flag(c_api::accept_ui() && clock_arm(true, false));
    1
}

/// gate.body_clock(1): the station people's animation times from the simulation's clock.
pub fn body_clock(lua: &mut Lua) -> i32 {
    let on = lua.number(1);
    lua.push_flag(c_api::accept_ui() && on == 1.0 && clock_arm(false, true));
    1
}

/// gate.body_clock_observe(1): animations without a noted play are answered by that clock too.
pub fn body_clock_observe(lua: &mut Lua) -> i32 {
    let on = lua.number(1);
    let clock = &STATE.clock;
    let ok = c_api::accept_ui()
        && on == 1.0
        && clock.installed.get() != 0
        && clock.clock_on.load(Ordering::SeqCst) != 0;
    if ok {
        clock.observe_on.swap(1, Ordering::SeqCst);
    }
    lua.push_flag(ok);
    1
}

/// Observe (1) or apply (2) shared load times to animations already playing.
pub fn body_clock_load(lua: &mut Lua) -> i32 {
    let mode = lua.number(1);
    let ok = c_api::accept_ui()
        && (mode == 1.0 || mode == 2.0)
        && super::load_clock::arm(if mode == 1.0 { 1 } else { 2 });
    lua.push_flag(ok);
    1
}

/// gate.body_clock_row(i): one clock row, or nil.
pub fn body_clock_row(lua: &mut Lua) -> i32 {
    row_push(lua, clock_row_write);
    1
}

/// gate.move_rng_status(): the MOVE_RNG row.
pub fn move_rng_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; 2048];
    lua.push_status_row(c"move_rng_status", &mut out, |row| {
        if c_api::accept_ui() {
            status_write(row);
            row.end()
        } else {
            0
        }
    });
    1
}
