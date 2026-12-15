//! The gap between two steps: the step boundary, the planner's loop and the count per step (C's rf_boundary,
//! rf_admit, rf_step_counted).
use core::ffi::c_uint;

use x4::c::{LargeInteger, Opaque};
use x4::data::{timer, timer_base};
use x4::{image, math, net};

use super::c_api::{self, Packet, Reply, TickFn};
use super::clock_read::{freq, qpc, ticks_of_us};
use super::frame_render::{poll, render};
use super::gap_close;
use super::interval_compute::frame_interval;
use super::passes_hold;
use super::permit_wire::{drain, due, held, resend, take};
use super::plan_choose::plan;
use super::ready_check::ready;
use super::state::STATE;
use super::types::{
    BACKGROUND_FPS, ESTIMATE_FADE, ESTIMATE_MIN_US, MARGIN_US, Pacing, Plan, PlanIn, STARTED, STOP_REASON,
};

/// The stop reasons of the loop: the game time moved, the window closed, the gap timed out.
const STOP_DRIFT: c_uint = 5;
/// The game window closed.
const STOP_CLOSED: c_uint = 6;
/// The session's time-out passed in the gap.
const STOP_TIMEOUT: c_uint = 7;
/// The report could not be sealed.
const STOP_SEAL: c_uint = 56;

/// Between a step's report and the next step: 0 = the permit for completed+1 is taken (step now), STARTED = a
/// render-only frame ran, otherwise the stop reason.
pub fn admit(original: Option<TickFn>, frame: Opaque, loading: u8, reply: Reply) -> c_uint {
    let want = c_api::completed_tick().wrapping_add(1);
    let mut pass_marked = false;
    loop {
        let ms = net::tick_count_ms();
        if c_api::closed_window() != 0 {
            return STOP_CLOSED;
        }
        if ms.wrapping_sub(STATE.gap_started.get()) > u64::from(c_api::session_timeout_ms()) {
            return STOP_TIMEOUT;
        }
        // A midstep picture whose step ended before its due time (render_midstep).
        c_api::midstep_draw_due();
        let reason = drain(reply);
        if reason != 0 {
            return reason;
        }
        // As the waits: only while the step's permit is missing. With it held, the window's later reports are in
        // flight, not lost.
        if !held(want) {
            resend(ms);
        }
        let drift = math::fabs(image::load_value::<f64>(&timer::global::GAME_TIME) - c_api::wait_game_time());
        if drift > c_api::wait_game_delta() {
            c_api::set_wait_game_delta(drift);
        }
        if drift > 0.0 {
            return STOP_DRIFT;
        }
        let now = qpc();
        let input = PlanIn {
            held: i32::from(held(want)),
            now,
            due: due(now),
            last_start: STATE.last_start.get(),
            interval: STATE.interval.get(),
            estimate: STATE.estimate.get().wrapping_add(ticks_of_us(MARGIN_US)),
            late_interval: if STATE.pacing.get() == Pacing::CLASSIC {
                0
            } else {
                freq() / i64::from(BACKGROUND_FPS)
            },
        };
        // Only a permit the gap waited for sets the phase: one held at the first look was in time, however late
        // the look.
        if input.held == 0 {
            STATE.inputs_missing.set(1);
        } else if STATE.inputs_missing.get() != 0 && STATE.inputs_at.get() == 0 {
            STATE.inputs_at.set(now);
        }
        let (choice, at, late) = plan(&input);
        if choice == Plan::STEP {
            c_api::set_pace_inputs_at(STATE.inputs_at.get());
            return take(want);
        }
        if at > now {
            pass_marked = false;
            // diagnostics/watches/step_watch.h: a wait, never a hang.
            c_api::step_watch_wait();
            poll(at);
            c_api::step_watch_waited();
            continue;
        }
        // A gap opens only with both passes parked; inside a gap they are held.
        if STATE.gap.get() == 0 && passes_hold::running() {
            STATE.pass_live.bump();
            if !pass_marked {
                c_api::mark_pass();
                pass_marked = true;
            }
            poll(now.wrapping_add(freq() / 2000));
            continue;
        }
        STATE.plan_due.set(input.due);
        // The waiting HUD (presentation/ui/stall_ui.h, C only).
        c_api::stall_before_render(ms, ms.wrapping_sub(STATE.gap_started.get()), i32::from(input.held == 0));
        return render(
            original,
            frame,
            loading,
            late,
            at.wrapping_add(input.estimate).wrapping_sub(input.due),
        );
    }
}

/// At the step boundary (report built): seal and send it, then plan. Without the preconditions (or for a joiner
/// before its handover, which takes its steps as fast as they come) this is the wire's own frame exactly.
pub fn boundary(
    original: Option<TickFn>,
    frame: Opaque,
    loading: u8,
    packet: Packet,
    reply: Reply,
    ft_begin: LargeInteger,
) -> c_uint {
    if !ready() || c_api::join_catching_up() != 0 {
        STATE.not_ready.bump();
        return if c_api::protocol5_on() != 0 {
            c_api::adapt_frame(packet, reply)
        } else {
            c_api::lookahead_frame(packet, reply)
        };
    }
    if c_api::protocol5_on() != 0 {
        let quiet = c_api::adapt_quiet_check();
        if quiet != 0 {
            return quiet;
        }
    }
    if c_api::seal(c_api::completed_tick(), packet) == 0 {
        return STOP_SEAL;
    }
    c_api::mark_send_time(c_api::completed_tick());
    c_api::send_new_report(c_api::completed_tick(), net::tick_count_ms());
    STATE.interval.set(frame_interval());
    if STATE.estimate.get() == 0 {
        // Until the first frame is measured.
        STATE.estimate.set(STATE.interval.get() / 2);
    }
    STATE.gap_started.set(net::tick_count_ms());
    STATE.ft_begin.set(ft_begin);
    STATE.gap_frames.set(0);
    STATE.inputs_at.set(0);
    STATE.inputs_missing.set(0);
    STATE.game_bits.set(image::load_value::<u64>(&timer::global::GAME_TIME));
    STATE.real_bits.set(image::load_value::<u64>(&timer::global::REAL_TIME));
    STATE.unpaused_bits.set(image::load_value::<u64>(&timer_base::global::UNPAUSED_REAL_TIME));
    let mut reason = admit(original, frame, loading, reply);
    if reason == STARTED {
        return reason;
    }
    if !gap_close::close() && reason == 0 {
        reason = STOP_REASON;
    }
    reason
}

/// Counted once per admitted step (both paths): the gap's histogram; with no frame drawn, the estimate fades.
pub fn step_counted() {
    if STATE.fps.get() == 0 {
        return;
    }
    STATE.steps.bump();
    let gap = STATE.gap_frames.get();
    STATE.last_gap.set(gap);
    if gap > STATE.max_gap.get() {
        STATE.max_gap.set(gap);
    }
    STATE.hist.bump_at(if gap < 4 { gap as usize } else { 4 });
    if gap == 0 && STATE.estimate.get() > ticks_of_us(ESTIMATE_MIN_US) {
        // None drawn: tried again in time.
        let e = STATE.estimate.get();
        STATE.estimate.set(e - e / ESTIMATE_FADE);
    }
    STATE.gap_frames.set(0);
}
