//! gate.script_rng(mode, mask, rows[, options]), gate.script_rng_status() and gate.script_rng_row(index) (C's
//! md/script_rng/script_rng_lua.h).
use x4::float::{floor, to_u64_c};
use x4::lua::Lua;
use x4::{Row, gate};

use super::c_api;
use super::row_write::{read_cursor, write_row};
use super::types::{MODE_KEY, MODE_OBSERVE};

/// The largest Lua number below which every integer is exact (2^53).
const EXACT_LIMIT: f64 = 9_007_199_254_740_992.0;
/// The highest options value (C's SCRIPT_RNG_OPTIONS).
const OPTIONS_ALL: f64 = 7.0;

/// gate.script_rng(mode, mask, rows[, options]): arm in 'key' or 'observe' mode (1 armed, 0 refused).
pub fn script_rng(lua: &mut Lua) -> i32 {
    let mode = match lua.text(1) {
        Some(b"key") => MODE_KEY,
        Some(b"observe") => MODE_OBSERVE,
        _ => -1,
    };
    let mask = lua.number(2);
    let rows = lua.number(3);
    // Absent: 0.
    let options = lua.number(4);
    let armed = mode >= 0
        && mask.is_finite()
        && (1.0..=7.0).contains(&mask)
        && floor(mask) == mask
        && (rows == 0.0 || rows == 1.0)
        && options.is_finite()
        && (0.0..=OPTIONS_ALL).contains(&options)
        && floor(options) == options
        && c_api::arm(mode, to_u64_c(mask) as u32, rows == 1.0, to_u64_c(options) as u32);
    lua.push_flag(armed);
    1
}

/// gate.script_rng_status(): the SCRIPT_RNG row (md/script_rng_hooks.h's status), or nil.
pub fn script_rng_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; 2560];
    lua.push_status_row(c"script_rng_status", &mut out, |row| {
        if gate::accept_frame_thread() {
            let mut n = 0;
            row.write_part(|rest| {
                n = c_api::status(rest);
                n
            });
            n
        } else {
            0
        }
    });
    1
}

/// gate.script_rng_row(index): one census row, or nil.
pub fn script_rng_row(lua: &mut Lua) -> i32 {
    let index = lua.number(1);
    let mut out = [0u8; 640];
    let mut n = 0;
    if gate::accept_frame_thread()
        && index.is_finite()
        && (0.0..EXACT_LIMIT).contains(&index)
        && floor(index) == index
    {
        let index = to_u64_c(index);
        let cursor = read_cursor();
        if (index as i64) < cursor {
            let mut row = Row::begin(&mut out);
            write_row(index, cursor, &mut row);
            n = row.end();
        }
    }
    if n != 0 {
        lua.push_text(&out[..n as usize]);
    } else {
        lua.push_nil();
    }
    1
}
