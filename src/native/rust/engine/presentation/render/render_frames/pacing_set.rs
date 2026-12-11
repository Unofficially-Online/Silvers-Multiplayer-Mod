//! The configuration: gate.render_pacing and gate.render_frames, before the start; afterwards the same values
//! only (C's rf_pacing_arm, rf_configure).
use core::ffi::{c_int, c_uint};

use x4::{CText, float, math};

use super::c_api;
use super::state::STATE;
use super::types::{BACKGROUND_FPS, FPS_MAX, Pacing, REFRESH_MIN};

/// A whole, finite number.
fn whole(value: f64) -> bool {
    math::isfinite(value) && float::floor(value) == value
}

/// gate.render_pacing(mode[, background fps[, display Hz]]); the third is a test's (the refresh rate to assume,
/// the window in front). True when taken (or, once started, when equal to what is set).
pub fn pacing_arm(mode: c_int, background: f64, display: f64, started: bool) -> bool {
    let pacing = Pacing::from(mode);
    if pacing != Pacing::CLASSIC
        && pacing != Pacing::EVEN
        && pacing != Pacing::FRAMES
        && pacing != Pacing::FRONT
    {
        return false;
    }
    if !whole(background) || background < 0.0 || background > f64::from(FPS_MAX) {
        return false;
    }
    if !whole(display)
        || !(0.0..=1000.0).contains(&display)
        || (display > 0.0 && display < f64::from(REFRESH_MIN))
    {
        return false;
    }
    let b: c_uint = if background > 0.0 { float::to_u32_c(background) } else { BACKGROUND_FPS };
    let test = float::to_u32_c(display);
    if started {
        return STATE.pacing.get() == pacing
            && STATE.background_fps.get() == b
            && STATE.refresh_test.get() == test;
    }
    STATE.pacing.set(pacing);
    STATE.background_fps.set(b);
    STATE.refresh_test.set(test);
    STATE.display_have.set(0);
    true
}

/// gate.render_frames(fps): after gate.tick_rate, above the tick rate and at most FPS_MAX.
pub fn configure(fps: f64, started: bool) -> bool {
    if !whole(fps) || fps <= f64::from(c_api::tick_hz()) || fps > f64::from(FPS_MAX) {
        return false;
    }
    if started {
        return STATE.fps.get() == float::to_u32_c(fps);
    }
    STATE.fps.set(float::to_u32_c(fps));
    STATE.stage.set(CText::of(c"armed"));
    true
}
