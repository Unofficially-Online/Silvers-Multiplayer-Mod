//! gate.md_resume_rng(), gate.md_resume_rng_status() and gate.md_resume_rng_row(index).
use x4::float::{floor, to_u64_c};
use x4::lua::Lua;
use x4::{Row, gate};

use super::c_api;
use super::status_write::{cursor_read, row_write, status_write};

/// The largest Lua number below which every integer is exact (2^53).
const EXACT_LIMIT: f64 = 9_007_199_254_740_992.0;

/// gate.md_resume_rng(): arm before the load (1 or 0).
pub fn md_resume_rng(lua: &mut Lua) -> i32 {
    lua.push_flag(c_api::arm());
    1
}

/// gate.md_resume_rng_status(): the MD_RESUME_RNG row, or nil.
pub fn md_resume_rng_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; 768];
    lua.push_status_row(c"md_resume_rng_status", &mut out, |row| {
        if gate::accept_frame_thread() {
            status_write(row);
            row.end()
        } else {
            0
        }
    });
    1
}

/// gate.md_resume_rng_row(i): the census row of keyed draw i, or nil.
pub fn md_resume_rng_row(lua: &mut Lua) -> i32 {
    let index = lua.number(1);
    let mut out = [0u8; 512];
    let mut n = 0;
    if gate::accept_frame_thread()
        && index.is_finite()
        && (0.0..EXACT_LIMIT).contains(&index)
        && floor(index) == index
    {
        let index = to_u64_c(index);
        let cursor = cursor_read();
        if (index as i64) < cursor {
            let mut row = Row::begin(&mut out);
            row_write(index, cursor, &mut row);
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
