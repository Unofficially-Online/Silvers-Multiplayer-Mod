//! The display (C's foot_predict/display.h, first half): the path, what a frame shows of it, and each step's
//! prediction with its correction. Every float operation in C's order and width.
use x4::float::to_u32_c;
use x4::math::{exp, fabs, floor, sqrt};

use super::c_api;
use super::guard_compute::wall_clip;
use super::model_compute::{quiet_ticks, tick_model};
use super::mouse_read::raw_k;
use super::poses_compute::{between, distance, dot, flat, minus, pitch_by, scaled, turn_rows};
use super::records_decode::{fold, input_at};
use super::spread_draw;
use super::state::STATE;
use super::types::{
    BIG_M, BIG_RAD, CHECKS, HIST, HORIZON_MAX, Input, Mode, Pose, RAMP, RESP, ROWS, Record, SMALL_M, SNAP_M,
    SNAP_RAD, Slot, Spread, TAU_MS, Walk,
};

/// The path at q (ticks after the step): before 0 back along the last step's motion, past the end on along its
/// last step.
pub fn path_at(p: &Slot, q: f64) -> Pose {
    let n = p.path_n;
    let mut out = Pose::ZERO;
    if q <= 0.0 || n == 0 {
        if p.path_motion != 0 {
            let s = if q < 0.0 || n == 0 { if q < 1.0 { q } else { 1.0 } } else { 0.0 };
            c_api::advance(&p.path[0], &p.path_dp, &p.path_w, s, &mut out);
        } else {
            out = p.path[0];
        }
        return out;
    }
    if q >= n as f64 {
        return between(&p.path[n as usize - 1], &p.path[n as usize], 1.0 + q - n as f64);
    }
    let i = to_u32_c(floor(q)) as usize;
    between(&p.path[i], &p.path[i + 1], q - i as f64)
}

/// What is shown at q: the place there, and the view's direction one step before, or at q with the mouse since
/// the step known (live); never past the path's end.
pub fn shown_at(p: &Slot, q: f64) -> Pose {
    let mut r = if p.live != 0 { q } else { q - 1.0 };
    if r > p.path_n as f64 {
        r = p.path_n as f64;
    }
    let mut out = path_at(p, q);
    let turn = path_at(p, r);
    out.r = turn.r;
    if p.small != 0 {
        // in a cockpit near the walker, softly
        let d = minus(&out.t, &p.path[0].t);
        // C's sum from +0.0 of squares (never -0.0) equals the dot product bit for bit.
        let m = sqrt(dot(&d, &d));
        if m > 1e-6 {
            let f = SMALL_M * (1.0 - exp(-m / SMALL_M)) / m;
            for ((x, from), along) in out.t.iter_mut().zip(p.path[0].t).zip(d) {
                *x = from + along * f;
            }
        }
    }
    out
}

/// The correction's decay factor `since` display ticks after the path's step.
fn decay(since: f64, dt: f64) -> f64 {
    exp(-(if since > 0.0 { since } else { 0.0 }) * dt * 1000.0 / TAU_MS)
}

/// What the frame at stage 2's offset s_cam (s_time: the display clock's, for the decay) shows of the own camera.
pub fn eval(p: &Slot, s_cam: f64, s_time: f64) -> Pose {
    eval_view(p, s_cam, s_time, None)
}

/// Only a displayed frame can withhold part of a turn, before applying the usual correction.
pub fn eval_view(p: &Slot, s_cam: f64, s_time: f64, spread: Option<&Spread>) -> Pose {
    let q = p.lead + s_cam;
    let dt = c_api::tick_dt();
    let mut out = shown_at(p, q);
    if p.path_model_p != 0 && q > 0.0 && p.path_n != 0 {
        for (x, up) in out.t.iter_mut().zip(p.path_up) {
            *x += up * p.path_v_un * dt * (s_cam - c_api::walk_shift());
        }
    }
    // A part the model does not draw: the place as stage 2's own camera has it, the step's pose on along its last
    // motion by s.
    if p.path_model_p == 0 || p.path_model_a == 0 {
        let mut x = Pose::ZERO;
        if p.path_motion != 0 {
            c_api::advance(&p.path[0], &p.path_dp, &p.path_w, s_cam, &mut x);
        } else {
            x = p.path[0];
        }
        if p.path_model_p == 0 {
            out.t = x.t;
        }
        if p.path_model_a == 0 {
            // the turn: between the last two steps, never past
            if p.path_motion != 0 {
                c_api::advance(
                    &p.path[0],
                    &p.path_dp,
                    &p.path_w,
                    if s_cam < 1.0 { s_cam - 1.0 } else { 0.0 },
                    &mut x,
                );
            }
            out.r = x.r;
        }
    }
    if let Some(s) = spread {
        if s.active != 0 {
            out.r = p.path[p.path_n as usize].r;
            if s.left[0] != 0.0 {
                turn_rows(&mut out, &p.path_up, -s.left[0]);
            }
            if s.left[1] != 0.0 {
                pitch_by(&mut out, &p.path_up, -s.left[1]);
            }
        } else if s.was_active != 0 && s_cam < 0.0 {
            out.r = p.path[p.path_n as usize - 1].r;
        }
    }
    let f = decay(s_time - p.s0_time, dt);
    let w = scaled(&p.cr, f);
    for (x, correction) in out.t.iter_mut().zip(p.cp) {
        *x += correction * f;
    }
    let mut e = [0.0; 9];
    c_api::exp_map(&w, &mut e);
    c_api::mul_into_b(&e, &mut out.r);
    out
}

/// Nothing to draw: no lead, no correction, no turn under way.
pub fn idle(p: &Slot) -> bool {
    p.lead <= 0.0
        && dot(&p.cp, &p.cp) < 1e-8
        && dot(&p.cr, &p.cr) < 1e-10
        && !(p.path_motion != 0 && dot(&p.path_w, &p.path_w) > 1e-14) // a turn: stage 2 would draw it on past the step
}

/// One diagnostic row for the step (when the rows are on).
fn row_add(p: &Slot, n: u64, got: u32, corr_m: f64, corr_rad: f64, err_m: f64, err_rad: f64) {
    if !STATE.rows_on.is_set() {
        return;
    }
    let seq = STATE.row_seq.get();
    let index = (seq % ROWS as u64) as usize;
    let mut r = STATE.ring.at(index);
    let input = input_at(p, n);
    r.seq = seq;
    r.tick = n;
    r.lag = p.lag;
    r.h = p.h;
    r.got = got;
    r.ready = (if p.ready_p != 0 { 1 } else { 0 }) | (if p.ready_a != 0 { 2 } else { 0 });
    r.lead = p.lead;
    r.speed = if p.have_v != 0 { sqrt(dot(&p.v, &p.v)) } else { 0.0 };
    r.corr_m = corr_m;
    r.corr_rad = corr_rad;
    r.err_m = err_m;
    r.err_rad = err_rad;
    r.now_m = p.now_m;
    r.now_rad = p.now_rad;
    r.yaw_rate = if p.rate_last_valid != 0 { p.rate_last[0] } else { 0.0 };
    r.guard = p.guard;
    r.keys = 0;
    if let Some(i) = input {
        r.keys = (i.fwd > 0.0) as u32
            | ((i.fwd < 0.0) as u32) << 1
            | ((i.strafe < 0.0) as u32) << 2
            | ((i.strafe > 0.0) as u32) << 3
            | (i.run as u32) << 4
            | (i.slow as u32) << 5
            | (i.crouch as u32) << 6
            | ((i.mouse[0] != 0.0 || i.mouse[1] != 0.0) as u32) << 7
            | ((i.turn != 0.0) as u32) << 8
            | ((i.look != 0.0) as u32) << 9;
    }
    STATE.ring.set_at(index, r);
    STATE.row_seq.set(seq.wrapping_add(1));
}

/// The turn or look input of an input (axis 0: turn, 1: look).
fn key_of(input: &Input, axis: usize) -> f64 {
    if axis != 0 { input.look } else { input.turn }
}

/// The input kept for tick `n - back`, None when n is not past `back` or it is not kept.
fn input_back(p: &Slot, n: u64, back: u64) -> Option<&Input> {
    if n > back { input_at(p, n - back) } else { None }
}

/// The walk the model starts from at the step's lagged input: the velocity, turn rates under way, where each key
/// stands in its press or after its release.
fn walk_start(p: &Slot, n: u64, lag: u64, start: &Input) -> Walk {
    let u = &p.up;
    let mut st = Walk {
        pose: p.pose,
        v: [0.0; 3],
        rate: [0.0; 2],
        u_prev: [0.0; 2],
        rel_rate: [0.0; 2],
        age: [0; 2],
        rel_age: [0; 2],
    };
    if p.have_v != 0 {
        st.v = if p.have_want != 0 { p.want } else { flat(&p.v, u) };
    }
    if p.have_motion != 0 {
        for axis in 0..2 {
            // a key or stick turn under way keeps its rate
            let mut keys = false;
            let mut j = 0u32;
            while j < quiet_ticks() && !keys {
                keys = matches!(input_back(p, n, lag + j as u64), Some(q) if key_of(q, axis) != 0.0);
                j += 1;
            }
            if keys && p.rate_last_valid != 0 {
                let r = p.rate_last[axis];
                st.rate[axis] = if fabs(r) < 0.05 {
                    0.0
                } else if r > 20.0 {
                    20.0
                } else if r < -20.0 {
                    -20.0
                } else {
                    r
                };
            }
        }
    }
    for axis in 0..2 {
        // where the start's key stands in its press or after its release
        let u0 = key_of(start, axis);
        st.u_prev[axis] = u0;
        st.age[axis] = 0;
        st.rel_age[axis] = RESP as u32;
        st.rel_rate[axis] = 0.0;
        for j in 1..RESP as u64 + 1 {
            let Some(q) = input_back(p, n, lag + j) else { break };
            let was = key_of(q, axis);
            if u0 != 0.0 {
                if was != u0 {
                    break;
                }
                st.age[axis] += 1;
            } else if was != 0.0 {
                st.rel_age[axis] = (j - 1) as u32;
                st.rel_rate[axis] = p.rel_rate[axis];
                break;
            }
        }
    }
    st
}

/// The model run from the lagged input through the records not in the camera yet: the poses 0..=got, got.
fn model_run(p: &mut Slot, slot: u32, n: u64, h: u32) -> ([Pose; HORIZON_MAX + 1], u32, [f64; 2]) {
    let mut turn = [0.0; 2];
    let lag = p.lag as u64;
    let mut model = [Pose::ZERO; HORIZON_MAX + 1];
    let mut got = 0u32;
    model[0] = p.pose;
    let start = if n > lag { input_at(p, n - lag).copied() } else { None };
    if let Some(start) = start {
        let mut bank = p.hist_bank[((n - lag) % HIST as u64) as usize];
        let mut st = walk_start(p, n, lag, &start);
        for k in 1..=h {
            let t = n - lag + k as u64;
            let mut input = Input::ZERO;
            if t <= n {
                let Some(q) = input_at(p, t) else { break };
                input = *q;
                bank = p.hist_bank[(t % HIST as u64) as usize];
            } else {
                let mut r = Record::ZERO;
                if c_api::record_pending(slot, 1, t, &mut r) == 0 {
                    break;
                }
                fold(&mut bank, Some(&r), t, &mut input);
            }
            let moving = input.mouse != [0.0; 2] || p.spread.left != [0.0; 2];
            let mouse = c_api::spread_on() != 0 && k == h && moving;
            let angles = tick_model(p, &input, &p.up, &mut st);
            if mouse {
                turn = angles;
            }
            wall_clip(p, n, &mut st.pose.t);
            model[k as usize] = st.pose;
            got = k; // the walk goes on from the wall, not from behind it
        }
        STATE.predictions.bump();
    }
    (model, got, turn)
}

/// The step's prediction: the path through the records not in the camera yet, the lead, the correction.
pub fn predict(p: &mut Slot, slot: u32, n: u64, s_cam: f64, s_time: f64) {
    let dt = c_api::tick_dt();
    let u = p.up;
    let mut h = c_api::pilot_delay().wrapping_add(p.lag);
    if h > HORIZON_MAX as u32 {
        h = HORIZON_MAX as u32;
    }
    let (model, got, turn) = model_run(p, slot, n, h);
    if got < h {
        STATE.short.bump();
    }
    if got != 0 {
        let c = &mut p.checks[((n + got as u64) % CHECKS as u64) as usize];
        c.due = n + got as u64;
        c.epoch = p.epoch;
        c.model = model[got as usize];
        c.hold = p.pose;
    }
    // The last step's display (before the path is replaced): its continuation at this frame, its path's end and
    // parts.
    let had = p.path_valid != 0 && p.path_tick.wrapping_add(1) == n && p.path_epoch == p.epoch;
    let lead_was = if had { p.lead } else { 0.0 };
    let cp_was = p.cp;
    let cr_was = p.cr;
    let mut f_was = 1.0;
    let old_n = if had { p.path_n } else { 0 };
    let old_p = had && p.path_model_p != 0;
    let old_a = had && p.path_model_a != 0;
    let mut cont = Pose::ZERO;
    let mut old_end = Pose::ZERO;
    if had {
        cont = eval(p, s_cam + 1.0, s_time + 1.0);
        old_end = p.path[old_n as usize];
        f_was = decay(s_time + 1.0 - p.s0_time, dt);
    }
    // The new path: per part the model's while ready, else the last step's motion (at most one step on).
    let mut dr = Pose::ZERO;
    if p.have_motion != 0 {
        c_api::advance(&p.pose, &p.dp, &p.w, 1.0, &mut dr);
    } else {
        dr = p.pose;
    }
    let live = (STATE.raw_ok.is_set() && raw_k(0) != 0.0) || c_api::look_now() != 0;
    p.live = (c_api::spread_on() == 0 && p.ready_a != 0 && got != 0 && live) as i32;
    p.path_model_p = (p.ready_p != 0 && p.guard == 0) as i32;
    p.path_model_a = (p.ready_a != 0) as i32;
    p.path_n = got;
    p.h = h;
    p.path_motion = p.have_motion;
    p.path_v_un = p.v_un;
    p.path_dp = p.dp;
    p.path_w = p.w;
    p.path_up = u;
    for k in 0..=got as usize {
        let base = if k != 0 { dr } else { p.pose };
        p.path[k].t = if p.path_model_p != 0 { model[k].t } else { base.t };
        p.path[k].r = if p.path_model_a != 0 { model[k].r } else { base.r };
    }
    let lead = lead_compute(p, &model, got, had, lead_was, old_n);
    p.lead = lead;
    p.s0_time = s_time;
    p.cp = [0.0; 3];
    p.cr = [0.0; 3];
    let mut corr_m = 0.0;
    let mut corr_rad = 0.0;
    if had && (lead_was > 0.0 || lead > 0.0) {
        let was = Previous {
            cont,
            old_end,
            cp: cp_was,
            cr: cr_was,
            f: f_was,
            n: old_n,
            p: old_p,
            a: old_a,
            lead: lead_was,
        };
        (corr_m, corr_rad) = correct(p, &was, got, s_cam, s_time);
    } else if had {
        // at lead 0: the rest decays
        p.cp = scaled(&cp_was, f_was);
        p.cr = scaled(&cr_was, f_was);
    }
    STATE.step_cp_m.set(sqrt(dot(&p.cp, &p.cp)));
    STATE.step_cr_rad.set(sqrt(dot(&p.cr, &p.cr)));
    STATE.step_n.bump();
    p.path_valid = 1;
    p.path_tick = n;
    p.path_epoch = p.epoch;
    if c_api::spread_on() != 0 && STATE.mode.get() == Mode::PRESENT {
        if got != 0 && got == h && p.path_model_a != 0 && lead == f64::from(got) {
            spread_draw::begin(&mut p.spread, &turn);
        } else {
            p.spread = Spread::ZERO;
        }
    }
    row_add(p, n, got, corr_m, corr_rad, p.err_p.model, p.err_a.model);
}

/// The new lead: ramped towards the path's length, all at once when nothing moves.
fn lead_compute(
    p: &Slot,
    model: &[Pose; HORIZON_MAX + 1],
    got: u32,
    had: bool,
    lead_was: f64,
    old_n: u32,
) -> f64 {
    let target = if p.path_model_p != 0 || p.path_model_a != 0 { got as f64 } else { 0.0 };
    let mut lead = lead_was + if target > lead_was { RAMP } else { -RAMP };
    if fabs(target - lead_was) <= RAMP {
        lead = target;
    }
    if had
        && got != 0
        && target > lead_was
        && old_n != 0
        && (p.have_motion == 0 || (c_api::norm3(&p.dp) < 1e-4 && c_api::norm3(&p.w) < 1e-5))
    {
        // nothing moves: the whole lead at once
        let mut still = true;
        let mut k = 0u32;
        while (k as f64) < lead_was + 1.0 && k < got && still {
            let m = &model[k as usize];
            still = distance(&m.t, &p.pose.t) < 1e-4 && c_api::angle(&m.r, &p.pose.r) < 1e-5;
            k += 1;
        }
        let last = &model[got as usize - 1];
        if still && distance(&last.t, &p.pose.t) < 1e-4 && c_api::angle(&last.r, &p.pose.r) < 1e-5 {
            lead = target;
        }
    }
    if !had || lead < 0.0 {
        lead = 0.0; // after a reset: from the simulated camera, the lead ramps again from the next step
    }
    if lead > got as f64 {
        lead = got as f64;
    }
    lead
}

/// The last step's display as the new step's correction needs it.
struct Previous {
    /// Its continuation at this frame.
    cont: Pose,
    /// Its path's end.
    old_end: Pose,
    /// Its place correction.
    cp: [f64; 3],
    /// Its angle correction.
    cr: [f64; 3],
    /// Its correction's decay at this frame.
    f: f64,
    /// Its path's length.
    n: u32,
    /// Its place was the model's.
    p: bool,
    /// Its angle was the model's.
    a: bool,
    /// Its lead.
    lead: f64,
}

/// The correction that keeps the display continuous at this frame, except for what this step's new inputs
/// change; answers the place and angle corrections for the row.
fn correct(p: &mut Slot, was: &Previous, got: u32, s_cam: f64, s_time: f64) -> (f64, f64) {
    let mut corr_m = 0.0;
    let mut corr_rad = 0.0;
    let raw = eval(p, s_cam, s_time);
    let overlap = was.n >= 1 && was.n - 1 <= got;
    let mut a = Pose::ZERO;
    let mut b = Pose::ZERO;
    let mut c = Pose::ZERO;
    if overlap {
        a = path_at(p, (was.n - 1) as f64);
        b = shown_at(p, was.lead + s_cam);
        c = shown_at(p, p.lead + s_cam);
    }
    // A part drawn as stage 2 draws it in both (not modelled): its correction decays, nothing new.
    if overlap && was.p && p.path_model_p != 0 {
        let m = minus(&was.old_end.t, &a.t);
        p.cp = core::array::from_fn(|i| was.cp[i] * was.f + m[i] + b.t[i] - c.t[i]);
        corr_m = sqrt(dot(&m, &m));
    } else if !was.p && p.path_model_p == 0 {
        p.cp = scaled(&was.cp, was.f);
    } else {
        p.cp = minus(&was.cont.t, &raw.t);
        corr_m = sqrt(dot(&p.cp, &p.cp));
    }
    let mut e = [0.0; 9];
    if !was.a && p.path_model_a == 0 {
        p.cr = scaled(&was.cr, was.f);
    } else if overlap && was.a && p.path_model_a != 0 {
        let mut m = [0.0; 3];
        let mut r = [0.0; 3];
        let mut em = [0.0; 9];
        let mut er = [0.0; 9];
        let mut ew = [0.0; 9];
        let mut t9 = [0.0; 9];
        c_api::mul_transposed(&was.old_end.r, &a.r, &mut e);
        c_api::log_map(&e, &mut m);
        c_api::mul_transposed(&b.r, &c.r, &mut e);
        c_api::log_map(&e, &mut r);
        let w = scaled(&was.cr, was.f);
        c_api::exp_map(&w, &mut ew);
        c_api::exp_map(&m, &mut em);
        c_api::exp_map(&r, &mut er);
        c_api::mul(&ew, &em, &mut t9);
        c_api::mul(&t9, &er, &mut e);
        c_api::log_map(&e, &mut p.cr);
        corr_rad = sqrt(dot(&m, &m));
    } else {
        c_api::mul_transposed(&was.cont.r, &raw.r, &mut e);
        c_api::log_map(&e, &mut p.cr);
        corr_rad = sqrt(dot(&p.cr, &p.cr));
    }
    // Larger than any walk's error: taken at once; large but a walk's: eased like any other (counted).
    let cpn = sqrt(dot(&p.cp, &p.cp));
    let crn = sqrt(dot(&p.cr, &p.cr));
    if cpn > SNAP_M || crn > SNAP_RAD {
        p.cp = [0.0; 3];
        p.cr = [0.0; 3];
        STATE.snaps.bump();
    } else if corr_m > BIG_M || corr_rad > BIG_RAD {
        STATE.eased.bump();
    }
    if cpn <= SNAP_M && crn <= SNAP_RAD && was.lead > 0.0 && p.lead == was.lead {
        // the prediction's own error (the lead steady)
        STATE.corr_n.bump();
        STATE.corr_m_sum.set(STATE.corr_m_sum.get() + corr_m);
        STATE.corr_rad_sum.set(STATE.corr_rad_sum.get() + corr_rad);
        if corr_m > STATE.corr_m_max.get() {
            STATE.corr_m_max.set(corr_m);
        }
        if corr_rad > STATE.corr_rad_max.get() {
            STATE.corr_rad_max.set(corr_rad);
        }
    }
    (corr_m, corr_rad)
}
