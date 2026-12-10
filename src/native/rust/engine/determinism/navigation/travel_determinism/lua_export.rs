//! The Lua methods: gate.travel_determinism(), gate.path_join_row(min_us), gate.travel_determinism_status().
use x4::lua::Lua;
use x4::{Row, float, math};

use super::c_api::{accept_ui, arm};
use super::rows_write::{write_join_row, write_status};

/// Bytes of the PATH_JOIN row's buffer (C's `char out[512]`).
const JOIN_ROW_BYTES: usize = 512;
/// Bytes of the status row's buffer (C's `char out[2048]`).
const STATUS_BYTES: usize = 2048;

/// gate.travel_determinism(): the kept C arming before the first frame; its answer (1 armed).
pub fn travel_determinism(lua: &mut Lua) -> i32 {
    lua.push_number(f64::from(arm()));
    1
}

/// gate.path_join_row(min_us): the last pathing join's parts when it took at least min_us (PATH_JOIN), else nil.
pub fn path_join_row(lua: &mut Lua) -> i32 {
    let us = lua.number(1);
    let mut out = [0u8; JOIN_ROW_BYTES];
    let mut n = 0;
    if accept_ui() && math::isfinite(us) && us >= 0.0 {
        n = write_join_row(&mut Row::begin(&mut out), float::to_u64_c(us));
    }
    if n != 0 {
        lua.push_text(&out[..n as usize]);
    } else {
        lua.push_nil();
    }
    1
}

/// gate.travel_determinism_status(): the module's status row, or nil.
pub fn travel_determinism_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; STATUS_BYTES];
    lua.push_status_row(c"travel_determinism_status", &mut out, |row| {
        if accept_ui() { write_status(row) } else { 0 }
    });
    1
}
