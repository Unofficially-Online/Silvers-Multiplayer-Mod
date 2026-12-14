//! Open the display window for the move worker and sample only on simulation steps.
use x4::{image, os};

use super::state::{account, bump};
use super::types::{AUTO, INTERPOLATE, MID, RENDER, SMOOTH, STEADY, STEP};
use super::{c_api as c, camera_sample as camera, clock_compute as clock, items_sample};
use super::{pace_measure as pace, wide_sample, x4_needs as x};

/// Expose the world offset during prediction and throughout a successful draw.
pub fn offset() -> f64 {
    if c::in_window.get() != 0 || c::open() != 0 { c::s_world.get() } else { 0.0 }
}

/// Midstep takes precedence over an ordinary render frame.
fn kind() -> i32 {
    if c::mid_open() != 0 {
        MID
    } else if c::render_frame.get() != 0 {
        RENDER
    } else {
        STEP
    }
}

/// Offset when the ordinary render clock is leading.
fn ordinary(kind: i32) -> f64 {
    if c::render_frame.get() == 0 {
        0.0
    } else if kind == MID {
        c::mid_offset()
    } else {
        clock::offset()
    }
}

/// Include the measured lateness of this particular kind of presentation.
fn smooth(estimate: i64, kind: i32, step: i64) -> f64 {
    let adjusted = estimate.wrapping_add(pace::late(kind));
    clock::smooth(adjusted, c::issued(), step, c::period())
}

/// Keep the smooth clock current even when the automatic clock is following the render offset.
fn automatic(estimate: i64, kind: i32, step: i64) {
    bump(&c::auto_frames);
    if clock::behind(c::mean_us() as u64, c::tick_hz()) != 0 {
        c::s_time.set(smooth(estimate, kind, step));
        bump(&c::auto_smooth_frames);
    } else {
        c::s_time.set(ordinary(kind));
        clock::follow(estimate.wrapping_add(pace::late(kind)), c::issued(), c::s_time.get());
    }
}

/// Compute both presentation times before handing the draw to the pacing queue.
fn presentation() {
    let present = clock::present(false);
    let step = clock::tick();
    let kind = kind();
    let mut estimate = present;
    match c::clock_mode.get() {
        STEADY => c::s_time.set(clock::steady(present, c::issued(), step)),
        SMOOTH => {
            estimate = clock::present(true);
            c::s_time.set(smooth(estimate, kind, step));
        }
        AUTO => {
            estimate = clock::present(true);
            automatic(estimate, kind, step);
        }
        _ if c::render_frame.get() != 0 => c::s_time.set(ordinary(kind)),
        _ => {}
    }
    clock::judder(present, c::issued(), c::s_time.get(), step);
    pace::drawn(c::issued() as f64 + c::s_time.get(), kind, estimate);
}

/// The camera and moving items select interpolation independently.
fn displacement(mode: i32) -> f64 {
    if mode == INTERPOLATE { c::s_time.get() - 1.0 } else { c::s_time.get() }
}

/// Drop both histories if the cache bank is unavailable.
fn reset() {
    camera::reset();
    items_sample::reset();
}

/// Take the step sample, then let nearby ships consume the finished item generation.
fn step_sample(bank: u32) {
    let start = os::performance_counter();
    c::selected_bank.set(bank);
    bump(&c::samples);
    if !camera::sample(bank) {
        bump(&c::sample_fail);
        reset();
    } else if c::motion_mode.get() != 0 {
        wide_sample::sample(bank);
        if c::items_valid.get() != 0 {
            c::ahead_step();
        }
    }
    c::sample_us.set(c::us(os::performance_counter().wrapping_sub(start)));
    account(&c::sample_us_sum, &c::sample_us_max, c::sample_us.get());
    c::last_tick.set(c::issued());
}

/// Start the move worker's display window before the predictors enter.
pub fn sample() {
    c::in_window.set(0);
    c::override_count.set(0);
    c::s_camera.set(0.0);
    c::s_world.set(0.0);
    c::s_time.set(0.0);
    if c::running() == 0 || c::fps() == 0 {
        return;
    }
    c::render_frame.set(i32::from(c::frame_open() != 0));
    presentation();
    c::s_world.set(displacement(c::motion_mode.get()));
    c::s_camera.set(displacement(c::camera_mode.get()));
    c::in_window.set(1);
    if c::render_frame.get() == 0 {
        c::crowd_sample();
    }
    if c::armed.get() == 0 || c::active() == 0 || c::render_frame.get() != 0 {
        return;
    }
    if c::ready() == 0 {
        return reset();
    }
    match c::bank_at(image::address(x::VIEW_INDEX)) {
        Some(bank @ 0..=1) => step_sample(bank),
        _ => reset(),
    }
}
