//! The Lua methods gate.map_fresh_wants(), gate.map_fresh_add(id), gate.map_fresh_row(id), gate.map_fresh_status().
use x4::lua::Lua;
use x4::{Row, math};

use super::{c_api, gaps_count, places_apply, status_write, wants_write};

/// A place's ID from the first argument: 0 when it is no runtime ID or the UI is not ready (mfresh_arg).
fn place_argument(lua: &Lua) -> u64 {
    let v = lua.number(1);
    if c_api::accept_ui() != 0
        && math::isfinite(v)
        && (1.0..1_099_511_627_776.0).contains(&v)
        && math::floor(v) == v
    {
        x4::float::to_u64_c(v)
    } else {
        0
    }
}

/// gate.map_fresh_wants(): what this client's map asked for, ten hex digits each, ',' between; nil none.
pub fn map_fresh_wants(lua: &mut Lua) -> i32 {
    let mut out = [0u8; 1024];
    if c_api::accept_ui() != 0 && wants_write::wants(&mut out) {
        let length = out.iter().position(|&b| b == 0).unwrap_or(out.len());
        lua.push_text(&out[..length]);
    } else {
        lua.push_nil();
    }
    1
}

/// gate.map_fresh_add(id): X4's refresh of a place; 1 done, 0 it is not here.
pub fn map_fresh_add(lua: &mut Lua) -> i32 {
    let id = place_argument(lua);
    let done = id != 0 && places_apply::add(id);
    lua.push_flag(done);
    1
}

/// gate.map_fresh_row(id): the diagnostic MAP_FRESH_ROW of a place; nil when refused.
pub fn map_fresh_row(lua: &mut Lua) -> i32 {
    let id = place_argument(lua);
    let mut out = [0u8; 320];
    let length = if id != 0 {
        match gaps_count::measure(id) {
            Some(measure) => {
                let mut row = Row::begin(&mut out);
                gaps_count::write(&mut row, &measure);
                row.end()
            }
            None => 0,
        }
    } else {
        0
    };
    if length != 0 {
        lua.push_text(&out[..usize::try_from(length).unwrap_or(0)]);
    } else {
        lua.push_nil();
    }
    1
}

/// gate.map_fresh_status(): the MAP_FRESH row.
pub fn map_fresh_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; 320];
    lua.push_status_row(c"map_fresh_status", &mut out, |row| {
        if c_api::accept_ui() != 0 {
            status_write::status(row);
            row.end()
        } else {
            0
        }
    });
    1
}
