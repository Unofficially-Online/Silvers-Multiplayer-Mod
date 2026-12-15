//! Each step's sample and each frame's shown camera (C's foot_predict/display.h, second half), with the key-to-motion
//! latency. Every float operation in C's order and width.
use x4::Address;
use x4::math::{fabs, sqrt};

use super::c_api;
use super::guard_compute::{guard_step, seat_ticks, small_place, wall_step};
use super::model_compute::{check_due, commit, learn, pitch_limit, reset};
use super::mouse_read::{raw_judge, raw_k, raw_read};
use super::path_compute::{eval_view, idle, predict};
use super::poses_compute::{distance, dot, flat, pitch, pitch_by, turn_rows, up_of};
use super::records_decode::bank_to;
use super::spread_draw;
use super::state::{ARMED, STATE};
use super::types::{
    EVENTS_MAX, GRAD_FADE, LAT_M, LAT_TICKS, Mode, PILOT_SLOTS, Pose, Record, STEP_M, STEP_RAD, Slot,
    reset as why,
};
use x4::data::input::proposed::{
    STATE_FP_MOVE_BACKWARD, STATE_FP_MOVE_FORWARD, STATE_FP_RUN_FORWARD, STATE_FP_STRAFE_LEFT,
    STATE_FP_STRAFE_RIGHT,
};

/// The states that start a latency measurement: forward, back, strafe left, strafe right, run forward.
const LATENCY_KEYS: [u32; 5] = [
    STATE_FP_MOVE_FORWARD,
    STATE_FP_MOVE_BACKWARD,
    STATE_FP_STRAFE_LEFT,
    STATE_FP_STRAFE_RIGHT,
    STATE_FP_RUN_FORWARD,
];

/// The QPC span since the latency's start, in ms.
fn ms_since_start() -> f64 {
    (c_api::qpc() - STATE.lat_t0.get()) as f64 * 1000.0 / c_api::freq() as f64
}

/// A movement key pressed while standing: its record is the newest pending one (captured in this tick).
fn latency_step(p: &Slot, slot: u32, n: u64) {
    if STATE.lat_open.is_set() {
        let reference = STATE.lat_ref.get();
        if !STATE.lat_sim_done.is_set() && distance(&p.pose.t, &reference[1]) > LAT_M {
            STATE.lat_sim_done.set(true);
            STATE.lat_n.bump_at(1);
            let ms = STATE.lat_ms.at(1) + ms_since_start();
            STATE.lat_ms.set_at(1, ms);
            STATE.lat_ticks.set_at(1, STATE.lat_ticks.at(1) + (n - STATE.lat_tick.get()) as f64);
        }
        if STATE.lat_disp_done.is_set() && STATE.lat_sim_done.is_set() {
            STATE.lat_open.set(false);
        } else if n > STATE.lat_tick.get() + LAT_TICKS {
            STATE.lat_open.set(false);
            STATE.lat_timeouts.bump();
        }
        return;
    }
    if p.have_v == 0 || !STATE.last_valid.is_set() {
        return;
    }
    let vh = flat(&p.v, &p.up);
    if sqrt(dot(&vh, &vh)) > 0.05 {
        return;
    }
    let mut r = Record::ZERO;
    if c_api::record_pending(slot, 1, n.wrapping_add(c_api::pilot_delay() as u64), &mut r) == 0 {
        return;
    }
    let mut i = 0u32;
    while i < r.count && (i as usize) < EVENTS_MAX {
        let e = r.events[i as usize];
        i += 1;
        if e.kind != c_api::STOCK_STATE || e.value == 0 || !LATENCY_KEYS.contains(&(e.id as u32)) {
            continue;
        }
        STATE.lat_open.set(true);
        STATE.lat_disp_done.set(false);
        STATE.lat_sim_done.set(false);
        STATE.lat_tick.set(n);
        STATE.lat_t0.set(c_api::qpc());
        STATE.lat_ref.set([STATE.last_pos.get(), p.pose.t]);
        return;
    }
}

/// The slot this client records (1 in slot-1 mode).
pub fn own() -> u32 {
    let slot = c_api::capture_slot();
    if slot != 0 { slot } else { 1 }
}

/// The step's sample (render_display's slot 10 entry of the step frame): this client's own player walks (anchor,
/// room, m2) or not (None); landed: it landed at this step; air: in the air 1, on the ground 0, unknown -1.
pub fn sample(anchor: Address, room: Address, m2: Option<&Pose>, landed: bool, air: i32) {
    if !ARMED.is_set() || STATE.mode.get() == Mode::OFF {
        return;
    }
    let slot = own();
    if slot < 1 || slot as usize > PILOT_SLOTS {
        return;
    }
    STATE.slots.with_mut(|slots| sample_slot(&mut slots[slot as usize], slot, anchor, room, m2, landed, air));
}

/// The sample into the own slot `p`.
fn sample_slot(
    p: &mut Slot,
    slot: u32,
    anchor: Address,
    room: Address,
    m2: Option<&Pose>,
    landed: bool,
    air: i32,
) {
    let n = c_api::issued();
    let dt = c_api::tick_dt();
    STATE.samples.bump();
    STATE.last_tick.set(n);
    bank_to(p, slot, n);
    let Some(m2) = m2.filter(|_| !room.is_null() && !anchor.is_null()) else {
        if p.have != 0 {
            reset(p, why::WALK);
        }
        p.have = 0;
        p.path_valid = 0;
        STATE.lat_open.set(false);
        return;
    };
    let mut cont = p.have != 0 && p.tick.wrapping_add(1) == n && p.anchor == anchor && p.room == room;
    if p.have == 0 {
        p.guard = seat_ticks();
        p.guard_at = n;
        STATE.guards.bump_at(0);
    } // the walk begins (got up from a seat): X4 moves the player
    if p.have != 0 && !cont {
        reset(p, if p.tick.wrapping_add(1) != n { why::GAP } else { why::ROOM });
    }
    let was = p.pose;
    let u = up_of(m2);
    let mut met = false;
    p.have_motion = 0;
    if cont {
        let mut dp = [0.0; 3];
        let mut w = [0.0; 3];
        c_api::motion_of(&was, m2, &mut dp, &mut w);
        if c_api::norm3(&dp) > STEP_M || c_api::norm3(&w) > STEP_RAD {
            reset(p, why::STEP);
            cont = false;
        } else {
            if landed {
                dp[1] = 0.0; // a landing: along the floor only, as stage 2 draws it
            }
            walk_step(p, n, dt, &was, m2, &u, dp, w, air);
            met = true;
        }
        commit(p, n);
    }
    if !cont {
        p.have_v = 0;
        p.have_v_prev = 0;
        p.slope = 0;
        p.v_un = 0.0;
        p.grad = [0.0; 3];
    }
    p.have = 1;
    p.tick = n;
    p.anchor = anchor;
    p.room = room;
    p.pose = *m2;
    p.up = u;
    p.small = small_place() as i32;
    if met {
        wall_step(p, n);
    }
    STATE.steps.bump();
    raw_judge(slot, n);
    let shift = c_api::walk_shift();
    predict(p, slot, n, c_api::s_camera() + shift, c_api::s_time() + shift);
    latency_step(p, slot, n);
}

/// A continued walk's step: the motion, the guard, the learning, the floor's gradient, the check due.
#[allow(clippy::too_many_arguments)]
fn walk_step(
    p: &mut Slot,
    n: u64,
    dt: f64,
    was: &Pose,
    m2: &Pose,
    u: &[f64; 3],
    dp: [f64; 3],
    w: [f64; 3],
    air: i32,
) {
    p.dp = dp;
    p.w = w;
    p.have_motion = 1;
    p.v_prev = p.v;
    p.have_v_prev = p.have_v;
    p.v = dp.map(|x| x / dt);
    p.have_v = 1;
    guard_step(p, n); // before the learning: a step the walk keys did not make teaches nothing of the walk
    learn(p, was, m2, n, u);
    // The vertical: along the floor with the walk, or drawn at s (a jump, a fall, a lift).
    let vv = dot(&p.v, u);
    let vv_prev = if p.have_v_prev != 0 { dot(&p.v_prev, u) } else { vv };
    let vh = flat(&p.v, u);
    let nh = sqrt(dot(&vh, &vh));
    let in_air = air == 1 || (air < 0 && fabs(vv - vv_prev) / dt > 3.0);
    if !in_air && nh > 0.3 && fabs(vv) <= 1.2 * nh {
        // walking on the floor: its gradient along this step's walk
        let d = vh.map(|x| x / nh);
        let along = dot(&p.grad, &d);
        let grad = p.grad;
        p.grad = core::array::from_fn(|i| (grad[i] - along * d[i]) * GRAD_FADE + vv / nh * d[i]);
        p.slope = 1;
        p.v_un = 0.0;
    } else if !in_air && nh <= 0.3 && fabs(vv) <= 0.05 + 1.2 * nh {
        p.slope = 1;
        p.v_un = 0.0;
    } else {
        p.slope = 0;
        p.v_un = vv;
    }
    check_due(p, n, m2);
}

/// Every frame of the step (before stage 2 decides what it draws): the shown own camera, kept for stage 2; the
/// latency's frame side.
pub fn frame(s_cam: f64, s_time: f64) {
    STATE.frame_valid.set(false);
    if !ARMED.is_set() || STATE.mode.get() == Mode::OFF {
        return;
    }
    let slot = own();
    if slot < 1 || slot as usize > PILOT_SLOTS {
        return;
    }
    STATE.slots.with_mut(|slots| frame_slot(&mut slots[slot as usize], s_cam, s_time));
}

/// The frame of the own slot `p`.
fn frame_slot(p: &mut Slot, s_cam: f64, s_time: f64) {
    if p.path_valid == 0 || p.path_tick != c_api::issued() {
        STATE.last_valid.set(false);
        return;
    }
    let spread = if c_api::spread_on() != 0 && p.spread.expected != 0 {
        spread_draw::picture(&mut p.spread);
        Some(&p.spread)
    } else {
        None
    };
    let mut x = eval_view(p, s_cam, s_time, spread);
    STATE.frames.bump();
    STATE.live_now.set(false);
    {
        let mut c = [0i32; 2];
        let mut sens = [0.0f32; 2];
        STATE.raw_ok.set(raw_read(&mut c, &mut sens));
        STATE.raw_tick.set(c_api::issued());
        STATE.raw.set(c);
        STATE.sens.set(sens);
    }
    let raw = STATE.raw.get();
    let mut look = [0.0; 2];
    let now = c_api::look_pending(look.as_mut_ptr()) != 0;
    let moved = has_look(now, look, STATE.raw_ok.is_set(), raw);
    if p.live != 0 && p.path_n != 0 && p.lead >= p.path_n as f64 && moved {
        let sens = STATE.sens.get();
        let (dpsi, dtheta) = if now {
            (p.gain[0] * look[0], p.gain[1] * look[1])
        } else {
            let yaw = p.gain[0] * sens[0] as f64 * (raw_k(0) * raw[0] as f64);
            let pitch = p.gain[1] * sens[1] as f64 * (raw_k(1) * raw[1] as f64);
            (yaw, pitch)
        };
        turn_rows(&mut x, &p.path_up, dpsi);
        let theta = pitch(&x, &p.path_up);
        let limit = pitch_limit(p);
        let mut next = theta + dtheta;
        if next > limit {
            next = limit;
        }
        if next < -limit {
            next = -limit;
        }
        if dtheta != 0.0 && (fabs(theta) <= limit || fabs(next) < fabs(theta)) {
            pitch_by(&mut x, &p.path_up, next - theta);
        }
        c_api::orthonormalize(&mut x.r);
        STATE.live_frames.bump();
        STATE.live_now.set(true);
    }
    if STATE.lat_open.is_set()
        && !STATE.lat_disp_done.is_set()
        && distance(&x.t, &STATE.lat_ref.get()[0]) > LAT_M
    {
        STATE.lat_disp_done.set(true);
        STATE.lat_n.bump_at(0);
        STATE.lat_ms.set_at(0, STATE.lat_ms.at(0) + ms_since_start());
        STATE.lat_ticks.set_at(0, STATE.lat_ticks.at(0) + (c_api::issued() - STATE.lat_tick.get()) as f64);
        if STATE.lat_sim_done.is_set() {
            STATE.lat_open.set(false);
        }
    }
    STATE.last_pos.set(x.t);
    STATE.last_shown.set(x);
    STATE.last_valid.set(true);
    if STATE.mode.get() == Mode::PRESENT && !idle(p) {
        STATE.frame_pose.set(x);
        STATE.frame_valid.set(true);
    }
}

/// Stage 2 draws the own walking camera from this frame's prediction.
pub fn leads() -> bool {
    STATE.frame_valid.is_set()
}

/// This frame's predicted camera into `out` (counted as drawn); false when there is none.
pub fn pose(out: &mut Pose) -> bool {
    if !STATE.frame_valid.is_set() {
        return false;
    }
    *out = STATE.frame_pose.get();
    STATE.drawn.bump();
    true
}

/// A closed look record has no pending motion, even when the raw counters still show a turn.
fn has_look(now: bool, pending: [f64; 2], raw_ok: bool, raw: [i32; 2]) -> bool {
    if now { pending[0] != 0.0 || pending[1] != 0.0 } else { raw_ok && raw != [0, 0] }
}

#[cfg(test)]
mod look_tests {
    use super::has_look;

    /// Only one input source drives a frame.
    #[test]
    fn pending_takes_precedence_over_raw_counts() {
        assert!(has_look(true, [0.0, -0.25], false, [0, 0]));
        assert!(!has_look(true, [0.0, 0.0], true, [9, 3]));
        assert!(has_look(false, [0.0, 0.0], true, [9, 3]));
        assert!(!has_look(false, [1.0, 0.0], false, [9, 3]));
    }
}
