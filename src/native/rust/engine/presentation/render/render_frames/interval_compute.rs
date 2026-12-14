//! The frame interval and when a render-only frame's picture is shown (C's rf_frame_interval,
//! rf_present_estimate; render_display's clock reads the second).
use x4::data::frame;
use x4::{image, os};

use super::c_api;
use super::clock_read::{freq, ticks_of_us};
use super::display_look;
use super::plan_choose::cap;
use super::state::STATE;
use super::types::{BACKGROUND_FPS, MARGIN_US, Pacing};

/// The configured cap, X4's own frame-rate limit when it is on and, with a pacing other than 'classic', the
/// display's refresh rate and the background cap; as counter ticks.
pub fn frame_interval() -> i64 {
    let limit = match image::read_global::<u8>(&frame::global::RATE_LIMIT_ENABLED) {
        Some(enabled) if enabled != 0 => image::read_global::<u32>(&frame::global::RATE_LIMIT_FPS),
        _ => None,
    };
    STATE.x4_limit.set(match limit {
        Some(0) => 60,
        Some(fps) => fps,
        None => 0,
    });
    let pacing = STATE.pacing.get();
    if pacing != Pacing::CLASSIC && os::thread_id() == c_api::main_thread() {
        display_look::look();
    }
    let fps = cap(
        STATE.fps.get(),
        STATE.x4_limit.get(),
        STATE.refresh.get(),
        STATE.focused.get() != 0,
        STATE.background_fps.get(),
        pacing,
    );
    STATE.eff_fps.set(fps);
    freq() / i64::from(fps)
}

/// The next FrameTick's start, when the current render-only frame's picture is shown.
pub fn present_estimate() -> i64 {
    // 'classic': its start + max(interval, estimate). Otherwise that when one more frame fits before the step is
    // due; a late frame: the next late frame's start, 1/60 s on; else the step's due time, no earlier than this
    // frame's end.
    let interval = STATE.interval.get();
    let estimate = STATE.estimate.get();
    let start = STATE.frame_start.get();
    let due = STATE.plan_due.get();
    let ahead = if interval > estimate { interval } else { estimate };
    let next = start.wrapping_add(ahead);
    if STATE.pacing.get() == Pacing::CLASSIC {
        return next;
    }
    if due <= start {
        // A late frame: the next one starts 1/60 s after this one.
        let gap = freq() / i64::from(BACKGROUND_FPS);
        return if gap > ahead { start.wrapping_add(gap) } else { next };
    }
    if next.wrapping_add(estimate).wrapping_add(ticks_of_us(MARGIN_US)) <= due {
        return next;
    }
    let end = start.wrapping_add(estimate);
    if due > end { due } else { end }
}
