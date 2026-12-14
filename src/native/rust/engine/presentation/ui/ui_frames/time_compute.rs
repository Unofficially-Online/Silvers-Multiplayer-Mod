//! The pure rules: the holomap's Move time brought to a frame's display time, and whether a UI pass fits a midstep.
use x4::math;

use super::c_api::BEHIND_PCT;
use super::types::{DT_MAX, DT_MIN, UI_MARGIN_US};

/// The (before, after) times for X4's Move to reach the frame's display time; None: nothing to do (uif_virtual).
/// last: the Move's last time; real: X4's real time now; base: the step's real time; s: display offset; step: a step.
#[allow(clippy::neg_cmp_op_on_partial_ord, clippy::manual_clamp)] // C's `!(x > y)` refuses NaN; C's two ifs
pub fn virtual_time(last: f64, real: f64, base: f64, s: f64, step: f64) -> Option<(f64, f64)> {
    if !(step > 0.0)
        || !math::isfinite(last)
        || !math::isfinite(real)
        || !math::isfinite(base)
        || !math::isfinite(s)
    {
        return None;
    }
    let mut s = s;
    if s < 0.0 {
        s = 0.0;
    }
    if s > 1.0 {
        s = 1.0;
    }
    let target = base + s * step;
    let dt = target - last;
    if !(dt >= DT_MIN) || dt > DT_MAX {
        return None;
    }
    Some((real - dt, target))
}

/// Whether a UI pass fits this midstep's budget, the steps not behind (uif_ui_fits).
pub fn ui_fits(busy_us: u64, mid_us: u64, ui_us: u64, tick_us: u64, window_mean_us: u64) -> bool {
    if tick_us == 0 {
        return true;
    }
    if window_mean_us != 0 && window_mean_us.wrapping_mul(100 - BEHIND_PCT) > tick_us.wrapping_mul(100) {
        return false;
    }
    busy_us.wrapping_add(mid_us).wrapping_add(ui_us).wrapping_add(UI_MARGIN_US) <= tick_us
}
