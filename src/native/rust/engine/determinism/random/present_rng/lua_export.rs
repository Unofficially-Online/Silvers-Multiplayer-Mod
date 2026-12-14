//! gate.present_rng(mode), gate.present_rng_trace(first, last), gate.present_rng_row(i) and
//! gate.present_rng_status().
use x4::Row;
use x4::float::{floor, to_u64_c};
use x4::lua::Lua;

use super::c_api;
use super::state::STATE;
use super::status_write::{row_write, status_write};

/// The largest Lua number below which every integer is exact (2^53).
const EXACT_LIMIT: f64 = 9_007_199_254_740_992.0;

/// The swap bits a mode names: nothing or true both entries, "effect", "combat", "hooks" neither; None for any
/// other text.
fn swap_of(mode: Option<&[u8]>) -> Option<u32> {
    match mode {
        None => Some(3),
        Some(b"effect") => Some(1),
        Some(b"combat") => Some(2),
        Some(b"hooks") => Some(0),
        Some(_) => None,
    }
}

/// gate.present_rng(mode): arm before the load (1 or 0).
pub fn present_rng(lua: &mut Lua) -> i32 {
    let swap = swap_of(lua.text(1));
    lua.push_flag(swap.is_some_and(|swap| c_api::accept_ui() && c_api::arm_mode(swap)));
    1
}

/// gate.present_rng_trace(first, last): every effect call of ticks first..last as a row (kind 1).
pub fn present_rng_trace(lua: &mut Lua) -> i32 {
    let first = lua.number(1);
    let last = lua.number(2);
    let mut ok = false;
    if c_api::accept_ui()
        && first.is_finite()
        && last.is_finite()
        && first >= 1.0
        && last >= first
        && last < EXACT_LIMIT
    {
        STATE.trace_first.set(to_u64_c(first));
        STATE.trace_last.set(to_u64_c(last));
        ok = true;
    }
    lua.push_flag(ok);
    1
}

/// gate.present_rng_row(i): ring row i, or nil.
pub fn present_rng_row(lua: &mut Lua) -> i32 {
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

/// gate.present_rng_status(): the PRESENT_RNG row, or nil.
pub fn present_rng_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; 1536];
    lua.push_status_row(c"present_rng_status", &mut out, |row| {
        if c_api::accept_ui() {
            status_write(row);
            row.end()
        } else {
            0
        }
    });
    1
}
