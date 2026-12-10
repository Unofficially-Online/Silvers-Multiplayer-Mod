//! Pilot predict's Lua methods (pilot_predict_lua.h; UI thread, the probe): gate.pilot_predict(mode, horizon,
//! tau_ms) arms it, gate.pilot_predict_frame(tick) runs one step after the pilot frame and answers the row,
//! gate.pilot_predict_status() and gate.pilot_predict_raw(slot) answer the rows.
use x4::Row;
use x4::float::{to_u32_c, to_u64_c};
use x4::lua::Lua;
use x4::math::{floor, isfinite};

use super::c_api;
use super::prediction_arm;
use super::slot_compute;
use super::state::STATE;
use super::status_write;
use super::types::{HORIZON_MAX, SLOTS, TAU_MAX_MS, mode};

/// The boot phase of the admitted window (gate.c's boot_phase 3).
const BOOT_WINDOW: i32 = 3;
/// Ticks stay below 2^53 (a double's whole numbers).
const TICK_LIMIT: f64 = 9_007_199_254_740_992.0;
/// gate.pilot_predict_frame's row buffer (C's out[2048]).
const ROW_BYTES: usize = 2048;
/// gate.pilot_predict_status's buffer (C's out[16384]).
const STATUS_BYTES: usize = 16384;
/// gate.pilot_predict_raw's buffer (C's out[768]).
const RAW_BYTES: usize = 768;

/// Whether `value` is a whole number (C's isfinite(v) && floor(v) == v).
fn whole(value: f64) -> bool {
    isfinite(value) && floor(value) == value
}

/// The mode a Lua text names, compared as C's strcmp (up to the first NUL); off for anything else.
fn mode_of(text: Option<&[u8]>) -> i32 {
    match text.map(|t| t.split(|&b| b == 0).next().unwrap_or(t)) {
        Some(b"observe") => mode::OBSERVE,
        Some(b"present") => mode::PRESENT,
        _ => mode::OFF,
    }
}

/// gate.pilot_predict(mode, horizon, tau_ms): 1 when armed (lua_pilot_predict).
pub fn pilot_predict(lua: &mut Lua) -> i32 {
    let arm_mode = mode_of(lua.text(1));
    let (horizon, tau) = (lua.number(2), lua.number(3));
    let ok = arm_mode != mode::OFF
        && c_api::accept_ui() != 0
        && whole(horizon)
        && horizon >= 0.0
        && horizon <= HORIZON_MAX as f64
        && whole(tau)
        && tau >= 0.0
        && tau <= f64::from(TAU_MAX_MS)
        && (STATE.armed.get() != 0 || c_api::gate_issued() == 0)
        && prediction_arm::arm(arm_mode, to_u32_c(horizon), to_u32_c(tau));
    lua.push_flag(ok);
    1
}

/// gate.pilot_predict_frame(tick): the row after one step, or nil and why ("ui" or "frame")
/// (lua_pilot_predict_frame).
pub fn pilot_predict_frame(lua: &mut Lua) -> i32 {
    let tick = lua.number(1);
    let mut out = [0u8; ROW_BYTES];
    let mut why: &[u8] = b"ui";
    let mut n = 0;
    if c_api::accept_ui() != 0
        && c_api::gate_active() != 0
        && c_api::boot_phase() == BOOT_WINDOW
        && whole(tick)
        && (1.0..TICK_LIMIT).contains(&tick)
    {
        why = b"frame";
        if slot_compute::frame(to_u64_c(tick)) {
            n = status_write::row(&mut Row::begin(&mut out));
        }
    }
    if n != 0 {
        lua.push_text(&out[..n as usize]);
        return 1;
    }
    lua.push_nil();
    lua.push_text(why);
    2
}

/// gate.pilot_predict_status(): the status row, or nil (lua_pilot_predict_status).
pub fn pilot_predict_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; STATUS_BYTES];
    lua.push_status_row(c"pilot_predict_status", &mut out, |row| {
        if c_api::accept_ui() != 0 && STATE.armed.get() != 0 { status_write::status(row) } else { 0 }
    });
    1
}

/// gate.pilot_predict_raw(slot): one slot's raw sample of the last tick, or nil (lua_pilot_predict_raw).
pub fn pilot_predict_raw(lua: &mut Lua) -> i32 {
    let slot = lua.number(1);
    let mut out = [0u8; RAW_BYTES];
    let n = if c_api::accept_ui() != 0 && whole(slot) && slot >= 1.0 && slot <= SLOTS as f64 {
        status_write::raw(to_u32_c(slot), &mut Row::begin(&mut out), RAW_BYTES)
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
