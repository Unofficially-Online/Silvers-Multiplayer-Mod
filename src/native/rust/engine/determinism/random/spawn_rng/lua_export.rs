//! gate.spawn_rng(mode), gate.spawn_rng_status() and gate.spawn_rng_row(i).
use x4::Row;
use x4::float::{floor, to_u64_c};
use x4::lua::Lua;

use super::c_api;
use super::session_arm::arm;
use super::state::STATE;
use super::status_write::{row_cursor, row_write, status_write};
use super::types::{KEY, OBSERVE};

/// The largest Lua number below which every integer is exact (2^53).
const EXACT_LIMIT: f64 = 9_007_199_254_740_992.0;

/// gate.spawn_rng(mode): 1 keys ship loadouts by the caller's generator state, 0 observes; 1 armed. Before the
/// load; any other mode answers 0.
pub fn spawn_rng(lua: &mut Lua) -> i32 {
    let mode = lua.number(1);
    let armed = (mode == 0.0 || mode == 1.0) && arm(if mode == 1.0 { KEY } else { OBSERVE });
    lua.push_flag(armed);
    1
}

/// gate.spawn_rng_status(): the SPAWN_RNG row through srow_done, or nil (C's 512-byte buffer).
pub fn spawn_rng_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; 512];
    let ui = c_api::accept_ui();
    let n = c_api::status_done(&mut out, ui, |row| {
        status_write(row);
        row.end()
    });
    if n != 0 {
        lua.push_text(&out[..n as usize]);
    } else {
        lua.push_nil();
    }
    1
}

/// gate.spawn_rng_row(i): row i by absolute index with its job (join_jobs_find), or nil.
pub fn spawn_rng_row(lua: &mut Lua) -> i32 {
    let index = lua.number(1);
    let mut out = [0u8; 512];
    let mut n = 0;
    if c_api::accept_ui() && index.is_finite() && (0.0..EXACT_LIMIT).contains(&index) && floor(index) == index
    {
        STATE.job.set(c_api::join_jobs_find());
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
