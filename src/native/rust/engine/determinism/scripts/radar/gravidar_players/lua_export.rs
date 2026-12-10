//! The Lua methods: gate.gravidar_players([N]), gate.gravidar_scanned(), gate.gravidar_players_status().
use x4::lua::Lua;
use x4::{float, math};

use super::c_api::{accept_ui, arm};
use super::marks_write::write_marks_armed;
use super::status_write::write_status;

/// The longest measurement period in ticks.
const EVERY_LIMIT: f64 = 100_000.0;
/// Bytes of the status row's buffer (C's `char out[512]`).
const STATUS_BYTES: usize = 512;

/// gate.gravidar_players([N]): the kept C arming after the overlap, N the measurement's period (none or 0: always
/// on); 1 when armed.
pub fn gravidar_players(lua: &mut Lua) -> i32 {
    let every = lua.number(1);
    let ok = accept_ui()
        && math::isfinite(every)
        && (0.0..=EVERY_LIMIT).contains(&every)
        && float::floor(every) == every
        && arm(float::to_u32_c(every));
    lua.push_flag(ok);
    1
}

/// gate.gravidar_scanned(): the scanned marks armed; 1 when armed.
pub fn gravidar_scanned(lua: &mut Lua) -> i32 {
    let ok = accept_ui() && write_marks_armed();
    lua.push_flag(ok);
    1
}

/// gate.gravidar_players_status(): the status row, or nil.
pub fn gravidar_players_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; STATUS_BYTES];
    lua.push_status_row(c"gravidar_players_status", &mut out, |row| {
        if accept_ui() { write_status(row) } else { 0 }
    });
    1
}
