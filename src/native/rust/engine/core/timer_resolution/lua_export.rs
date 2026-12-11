//! The Lua surface (the probe, UI thread): gate.timer_resolution(ms), gate.full_speed() and
//! gate.timer_resolution_status().
use x4::lua::Lua;
use x4::{Row, float, math};

use super::c_api::accept_ui;
use super::status_write::status;
use super::{period_arm, throttling_arm};

/// Bytes of the status method's buffer.
const STATUS_BYTES: usize = 64;

/// gate.timer_resolution(ms) (C's lua_timer_resolution): 1 when a whole period of 1..15 ms is set.
pub fn timer_resolution(lua: &mut Lua) -> i32 {
    let ms = lua.number(1);
    let ok = math::isfinite(ms)
        && (1.0..=15.0).contains(&ms)
        && math::floor(ms) == ms
        && period_arm::arm(float::to_u32_c(ms));
    lua.push_flag(ok);
    1
}

/// gate.full_speed() (C's lua_full_speed): the flags set, 0 when Windows refuses or the call is not accepted.
pub fn full_speed(lua: &mut Lua) -> i32 {
    let flags = if accept_ui() { f64::from(throttling_arm::arm()) } else { 0.0 };
    lua.push_number(flags);
    1
}

/// gate.timer_resolution_status() (C's lua_timer_resolution_status): the row, or nil.
pub fn timer_resolution_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; STATUS_BYTES];
    let n = if accept_ui() {
        let mut row = Row::begin(&mut out);
        status(&mut row);
        row.end()
    } else {
        0
    };
    if n != 0 {
        lua.push_text(&out[..n as usize]);
    } else {
        lua.push_nil();
    }
    1
}
