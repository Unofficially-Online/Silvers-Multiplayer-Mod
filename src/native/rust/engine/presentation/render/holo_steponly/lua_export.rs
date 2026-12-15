//! The Lua methods gate.holo_steponly(mode) (1 HUD holo maps, 2 every holo map, 0 off; 1 when it stands so) and
//! gate.holo_steponly_status() (the HOLO_STEPONLY row; counts since the arming).
use x4::Row;
use x4::float::to_i32_c;
use x4::lua::Lua;

use super::{entry_swap, status_write};

/// Bytes of the status row.
const STATUS_BYTES: usize = 384;

/// gate.holo_steponly(mode).
pub fn holo_steponly(lua: &mut Lua) -> i32 {
    let mode = lua.number(1);
    let ok = (0.0..=2.0).contains(&mode) && {
        let mode = to_i32_c(mode) as u32;
        if mode == 0 {
            entry_swap::restore();
            true
        } else {
            entry_swap::install(mode)
        }
    };
    lua.push_flag(ok);
    1
}

/// gate.holo_steponly_status().
pub fn holo_steponly_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; STATUS_BYTES];
    let mut row = Row::begin(&mut out);
    status_write::status(&mut row);
    let n = row.finish().min(STATUS_BYTES - 1);
    lua.push_text(&out[..n]);
    1
}
