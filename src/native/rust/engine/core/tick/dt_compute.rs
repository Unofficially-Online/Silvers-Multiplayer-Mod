//! The step length: dt = 1/hz, one double division, the same bits on every client for any whole rate.
use core::ffi::c_uint;

use super::state::{STEP_SPEED, TICK_HZ};
use super::types::{TICK_HZ_MAX, TICK_HZ_MIN};

/// A whole rate the gate runs (C's gate_tick_hz_valid).
pub fn hz_valid(hz: c_uint) -> bool {
    (TICK_HZ_MIN..=TICK_HZ_MAX).contains(&hz)
}

/// The real time of the step that runs now (C's gate_tick_dt).
pub fn tick_dt() -> f64 {
    1.0 / f64::from(TICK_HZ.get())
}

/// The game time of the step that runs now: dt times SETA's factor (C's gate_step_dt).
pub fn step_dt() -> f64 {
    tick_dt() * STEP_SPEED.get()
}
