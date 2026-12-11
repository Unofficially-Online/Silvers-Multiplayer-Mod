//! gate.tick_rate(hz, pace): the rate and pacing before the start (C's gate_tick_configure).
use x4::{float, math};

use super::dt_compute::hz_valid;
use super::state::{TICK_BASE, TICK_HZ, TICK_PACE};

/// The highest rate looked at before the whole-rate check.
const HZ_CEILING: f64 = 1000.0;

/// Sets a whole rate of 20..60 and pacing 0 or 1 before the start; afterwards (a reloaded UI state) only the
/// same values pass.
pub fn configure(hz: f64, pace: f64, started: bool) -> bool {
    if !math::isfinite(hz)
        || math::floor(hz) != hz
        || !(1.0..=HZ_CEILING).contains(&hz)
        || !hz_valid(float::to_u32_c(hz))
        || (pace != 0.0 && pace != 1.0)
    {
        return false;
    }
    if started {
        return TICK_BASE.get() == float::to_u32_c(hz) && TICK_PACE.get() == float::to_i32_c(pace);
    }
    TICK_BASE.set(float::to_u32_c(hz));
    TICK_HZ.set(TICK_BASE.get());
    TICK_PACE.set(float::to_i32_c(pace));
    true
}
