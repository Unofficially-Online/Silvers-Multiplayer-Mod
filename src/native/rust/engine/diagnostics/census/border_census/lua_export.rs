//! The Lua methods: gate.border_census(), gate.border_census_status(), gate.border_row(i).
use x4::lua::Lua;
use x4::{Row, float, math};

use super::c_api;
use super::state::ROWS;
use super::{border_arm, rows_write, status_write};

/// gate.border_census(): arm the census; 1 when armed.
pub fn border_census(lua: &mut Lua) -> i32 {
    let armed = c_api::accept_ui() != 0 && border_arm::arm();
    lua.push_flag(armed);
    1
}

/// gate.border_census_status(): the status row.
pub fn border_census_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; 768];
    lua.push_status_row(c"border_census_status", &mut out, |row| {
        if c_api::accept_ui() != 0 { status_write::status(row) } else { 0 }
    });
    1
}

/// gate.border_row(i): the pair row i (an empty text for an empty slot); nil past the end.
pub fn border_row(lua: &mut Lua) -> i32 {
    let index = lua.number(1);
    let mut out = [0u8; 256];
    let mut length = -1;
    if c_api::accept_ui() != 0 && math::isfinite(index) && (0.0..ROWS as f64).contains(&index) {
        length = rows_write::row(&mut Row::begin(&mut out), float::to_u32_c(index));
    }
    if length < 0 {
        lua.push_nil();
    } else {
        lua.push_text(&out[..length as usize]);
    }
    1
}
