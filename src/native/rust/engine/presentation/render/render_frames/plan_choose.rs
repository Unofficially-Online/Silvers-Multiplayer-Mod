//! The planner and the pacing cap, both pure (C's rf_plan, rf_cap).
use core::ffi::c_uint;

use super::types::{Pacing, Plan, PlanIn, REFRESH_MIN};

/// STEP when the step is due (or nothing fits before it and the permit is here), RENDER with the earliest start
/// otherwise; `late` when that frame does not fit before the deadline. Answers (plan, start, late).
pub fn plan(input: &PlanIn) -> (Plan, i64, bool) {
    // `late`: waiting for a permit. A late frame keeps late_interval from the previous frame when that is the
    // longer one.
    let mut next = input.last_start.wrapping_add(input.interval);
    if next < input.now {
        next = input.now;
    }
    if next.wrapping_add(input.estimate) <= input.due {
        return (Plan::RENDER, next, false);
    }
    if input.held != 0 {
        return (Plan::STEP, next, false);
    }
    if input.late_interval > input.interval {
        next = input.last_start.wrapping_add(input.late_interval);
        if next < input.now {
            next = input.now;
        }
    }
    (Plan::RENDER, next, true)
}

/// The frames a second for the configured cap, X4's limit (0: off), the display's refresh rate (0: unknown) and
/// the focus; never 0.
pub fn cap(
    fps: c_uint,
    x4_limit: c_uint,
    refresh: c_uint,
    focused: bool,
    background: c_uint,
    pacing: Pacing,
) -> c_uint {
    let mut fps = fps;
    if x4_limit != 0 && x4_limit < fps {
        fps = x4_limit;
    }
    if pacing != Pacing::CLASSIC {
        if refresh >= REFRESH_MIN && refresh < fps {
            fps = refresh;
        }
        if !focused && background != 0 && background < fps {
            fps = background;
        }
    }
    if fps != 0 { fps } else { 1 }
}
