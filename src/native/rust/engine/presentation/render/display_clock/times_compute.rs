//! The frame's display time (C's dclk_frame_enter / _leave): one slot 10 call on the MoveWorker, before X4's
//! render. The step's thread time advanced by the display offset, at most one step either way, never back.
use x4::data::render;
use x4::image;

use super::c_api;
use super::state::STATE;

/// This frame's display time for the named draws, and the half of the render lists this call writes.
pub fn enter() {
    let frame = &STATE.frame;
    frame.valid.set(0);
    if STATE.mode.get() == 0 {
        return;
    }
    let now = c_api::thread_time_at();
    if now.is_null() || !now.load_plain::<f64>().is_finite() {
        return;
    }
    let t = now.load_plain::<f64>();
    let tick = c_api::stats_issued();
    let step_t = frame.step_t.get();
    if step_t < 0.0 || t < step_t - 1.0 || t - step_t > 1.0 {
        // A load, a jump.
        frame.step_t.set(t);
        frame.step_tick.set(tick);
        frame.dt.set(0.0);
        frame.last.set(-1.0);
    } else if t < step_t {
        // A thread time a little behind the last step's: the frame is held below.
    } else if tick != frame.step_tick.get() {
        // A step: what it advanced (0 paused).
        frame.dt.set(t - step_t);
        frame.step_t.set(t);
        frame.step_tick.set(tick);
    }
    let mut s = match STATE.offset_test.get() {
        Some(offset_test) => offset_test(),
        None => c_api::display_offset(),
    };
    if !s.is_finite() {
        s = 0.0;
    }
    // C's two compares on a finite s ('interpolate', the default motion, draws between the last two steps: s - 1).
    s = s.clamp(-1.0, 1.0);
    let mut d = t + s * frame.dt.get();
    if d > t + frame.dt.get() {
        d = t + frame.dt.get();
        frame.clamped.bump();
    }
    if d < t - frame.dt.get() {
        d = t - frame.dt.get();
        frame.clamped.bump();
    }
    let last = frame.last.get();
    if last >= 0.0 {
        if d < last {
            // Held: a drawn frame's time never goes back (back= counts the holds).
            frame.back.bump();
            d = last;
        }
        if d > last {
            frame.moved.bump();
        } else {
            frame.still.bump();
        }
    }
    frame.last.set(d);
    frame.t.set(t);
    frame.d.set(d);
    frame.s.set(s);
    frame.valid.set(1);
    frame.frames.bump();
    // The half this slot 10 call writes: the main thread draws it after its next flip.
    let mut index = 0i32;
    if c_api::sample_read_i32(image::address(render::global::READ_INDEX.rva), &mut index) {
        let half = ((index ^ 1) & 1) as usize;
        STATE.half_d.set_at(half, d);
        STATE.half_frame.set_at(half, frame.frames.get());
    }
}

/// After X4's render in slot 10: no display time until the next call.
pub fn leave() {
    STATE.frame.valid.set(0);
}
