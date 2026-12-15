//! The model, its checks and readiness (C's foot_predict/model.h): every float operation in C's order and width.
use x4::float::to_u32_c;
use x4::math::{ceil, exp, fabs, log, sqrt};

use super::c_api;
use super::poses_compute::{axes, distance, dot, flat, pitch, pitch_by, turn_rows, yaw};
use super::records_decode::input_at;
use super::state::STATE;
use super::types::{
    COMMIT, ERR_ALPHA, ErrorMean, FEATURES, FORGET, Fit, Input, LAGS, PEND, PITCH_CAP, PITCH_FLOOR, Pose,
    QUIET_S, READY_N, RESP, RESPONSE, SPEED_FORGET, STEADY, STUCK_TICKS, Slot, Walk,
};

/// One sample into a fit (with forgetting).
pub fn fit_add(f: &mut Fit, x: f64, y: f64) {
    f.sxx = FORGET * f.sxx + x * x;
    f.sxy = FORGET * f.sxy + x * y;
    f.syy = FORGET * f.syy + y * y;
    f.n = FORGET * f.n + 1.0;
    f.moved = FORGET * f.moved + if x != 0.0 { 1.0 } else { 0.0 };
}

/// The ticks a turn's rate needs to die away after its release.
pub fn quiet_ticks() -> u32 {
    to_u32_c(ceil(QUIET_S / c_api::tick_dt()))
}

/// The fit's gain k (0 before any x).
pub fn fit_gain(f: &Fit) -> f64 {
    if f.sxx > 1e-12 { f.sxy / f.sxx } else { 0.0 }
}

/// The part of the samples' y the fit leaves unexplained (0..1).
pub fn fit_unexplained(f: &Fit) -> f64 {
    let r = if f.sxx > 1e-12 { f.syy - f.sxy * f.sxy / f.sxx } else { f.syy };
    if r > 0.0 { r / (f.syy + 1e-12) } else { 0.0 }
}

/// The mouse gain of an axis: X4's rule, or what the steps showed instead.
pub fn mouse_gain(p: &Slot, axis: usize) -> f64 {
    p.gain[axis]
}

/// The pitch limit: the largest pitch seen, between the floor and the cap.
pub fn pitch_limit(p: &Slot) -> f64 {
    let l = if p.pitch_max > PITCH_FLOOR { p.pitch_max } else { PITCH_FLOOR };
    if l < PITCH_CAP { l } else { PITCH_CAP }
}

/// The speed model's features of an input for an axis (0: forward, 1: strafe).
pub fn features(axis: usize, input: &Input) -> [f64; FEATURES] {
    let mut x = [0.0; FEATURES];
    if axis == 0 {
        x[0] = (input.fwd > 0.0) as i32 as f64;
        x[1] = (input.fwd < 0.0) as i32 as f64;
        x[3] = (input.run != 0 && input.fwd > 0.0) as i32 as f64;
        x[6] = (input.strafe != 0.0) as i32 as f64;
    } else {
        x[2] = 1.0;
        x[6] = (input.fwd != 0.0) as i32 as f64;
    }
    x[4] = input.slow as f64;
    x[5] = input.crouch as f64;
    x
}

/// The walk's speed for an axis and input (m/s).
pub fn speed(p: &Slot, axis: usize, input: &Input) -> f64 {
    let x = features(axis, input);
    let mut y = 0.0;
    for i in 0..FEATURES {
        y += p.theta[i] * x[i];
    }
    exp(if y > 3.5 {
        3.5
    } else if y < -6.0 {
        -6.0
    } else {
        y
    })
}

/// One steady sample of an axis's speed (log), recursive least squares.
pub fn speed_fit(p: &mut Slot, axis: usize, input: &Input, y: f64) {
    let x = features(axis, input);
    let mut px = [0.0; FEATURES];
    let mut d = SPEED_FORGET;
    let mut e = y;
    let mut trace = 0.0;
    for i in 0..FEATURES {
        px[i] = 0.0;
        for j in 0..FEATURES {
            px[i] += p.covariance[i * FEATURES + j] * x[j];
        }
        d += x[i] * px[i];
        e -= p.theta[i] * x[i];
    }
    for i in 0..FEATURES {
        p.theta[i] += px[i] / d * e;
    }
    for i in 0..FEATURES {
        for j in 0..FEATURES {
            let q = &mut p.covariance[i * FEATURES + j];
            *q = (*q - px[i] * px[j] / d) / SPEED_FORGET;
        }
    }
    for i in 0..FEATURES {
        trace += p.covariance[i * FEATURES + i];
    }
    if trace > 1e4 {
        for q in p.covariance.iter_mut() {
            *q *= 1e4 / trace;
        }
    }
    for i in 0..FEATURES {
        if x[i] != 0.0 {
            p.used[i] = p.used[i].wrapping_add(1);
        }
    }
}

/// The velocity the keys ask for along the heading h and right rt.
pub fn desired(p: &Slot, input: &Input, h: &[f64; 3], rt: &[f64; 3]) -> [f64; 3] {
    let f = if input.fwd != 0.0 {
        (if p.sign[0] < 0.0 { -1.0 } else { 1.0 }) * input.fwd * speed(p, 0, input)
    } else {
        0.0
    };
    let s = if input.strafe != 0.0 {
        (if p.sign[1] < 0.0 { -1.0 } else { 1.0 }) * input.strafe * speed(p, 1, input)
    } else {
        0.0
    };
    [f * h[0] + s * rt[0], f * h[1] + s * rt[1], f * h[2] + s * rt[2]]
}

/// The part of the difference the velocity goes per tick (at most all).
pub fn response() -> f64 {
    let k = RESPONSE * c_api::tick_dt();
    if k < 1.0 { k } else { 1.0 }
}

/// The velocity one tick towards the target.
pub fn respond(target: &[f64; 3], v: &mut [f64; 3]) {
    let k = response();
    for (x, aim) in v.iter_mut().zip(target) {
        *x += (aim - *x) * k;
    }
}

/// A turn key's response table: one sample at tick k into the running mean (over the last 50).
pub fn resp_add(mean: &mut [f64; RESP], count: &mut [f64; RESP], k: u32, y: f64) {
    if k as usize >= RESP || !y.is_finite() {
        return;
    }
    let k = k as usize;
    count[k] += 1.0;
    mean[k] += (y - mean[k]) / if count[k] < 50.0 { count[k] } else { 50.0 };
}

/// The table's value at tick k (past the table its last tick), once seen twice.
pub fn resp_at(mean: &[f64; RESP], count: &[f64; RESP], k: u32) -> Option<f64> {
    let k = if k as usize >= RESP { RESP - 1 } else { k as usize };
    if count[k] < 2.0 {
        return None;
    }
    Some(mean[k])
}

/// The turn and look keys' rate at the next tick (input u): X4's own response as learned, else the steady fit.
pub fn rate_step(p: &Slot, axis: usize, s: &mut Walk, u: f64) -> f64 {
    let rate = s.rate[axis];
    if u != 0.0 {
        if u == s.u_prev[axis] {
            if s.age[axis] < 1000 {
                s.age[axis] += 1;
            }
        } else {
            s.age[axis] = 0;
        }
        s.u_prev[axis] = u;
        if let Some(g) = resp_at(&p.turn_on[axis], &p.turn_on_n[axis], s.age[axis]) {
            return g * u;
        }
    } else {
        if s.u_prev[axis] != 0.0 {
            s.rel_rate[axis] = rate;
            s.rel_age[axis] = 0;
            s.u_prev[axis] = 0.0;
        } else if s.rel_age[axis] < 1000 {
            s.rel_age[axis] += 1;
        }
        if s.rel_age[axis] as usize >= RESP {
            return 0.0;
        }
        if p.turn_off_n[axis][0] >= 2.0 {
            // learned: along the deceleration (past its learned ticks on at its last slope)
            let k = s.rel_age[axis];
            let mut j = k;
            while j != 0 && p.turn_off_n[axis][j as usize] < 2.0 {
                j -= 1;
            }
            let mut gone = p.turn_off[axis][j as usize];
            if j < k {
                let mut slope = if j != 0 {
                    p.turn_off[axis][j as usize] - p.turn_off[axis][j as usize - 1]
                } else {
                    p.turn_off[axis][0]
                };
                if slope <= 1e-3 {
                    slope = fabs(s.rel_rate[axis]);
                }
                gone += (k - j) as f64 * slope;
            }
            let left = fabs(s.rel_rate[axis]) - gone;
            return if left > 0.0 { if s.rel_rate[axis] > 0.0 { left } else { -left } } else { 0.0 };
        }
    }
    if p.rate[axis].moved < 3.0 {
        return if u != 0.0 { rate } else { 0.0 }; // no fit yet: a held key keeps the rate seen
    }
    let mut d = fit_gain(&p.rate[axis]) * u - rate;
    let limit = p.rate_acc[axis] * c_api::tick_dt();
    if limit > 0.0 && fabs(d) > limit {
        d = if d > 0.0 { limit } else { -limit };
    }
    rate + d
}

/// One update of the walk (X4's walk update): the look, then the motion in the new heading.
pub fn tick_model(p: &Slot, input: &Input, u: &[f64; 3], s: &mut Walk) -> [f64; 2] {
    let dt = c_api::tick_dt();
    {
        let r0 = rate_step(p, 0, s, input.turn);
        let r1 = rate_step(p, 1, s, input.look);
        s.rate[0] = r0;
        s.rate[1] = r1;
    }
    let dpsi = mouse_gain(p, 0) * input.mouse[0] + s.rate[0] * dt;
    let dtheta = mouse_gain(p, 1) * input.mouse[1] + s.rate[1] * dt;
    let mut turn = [dpsi, 0.0];
    if dpsi != 0.0 {
        turn_rows(&mut s.pose, u, dpsi);
    }
    if dtheta != 0.0 {
        let theta = pitch(&s.pose, u);
        let limit = pitch_limit(p);
        let mut next = theta + dtheta;
        if next > limit {
            next = limit;
        }
        if next < -limit {
            next = -limit;
        }
        if fabs(next) <= limit || fabs(next) < fabs(theta) {
            turn[1] = next - theta;
            pitch_by(&mut s.pose, u, next - theta);
        }
    }
    c_api::orthonormalize(&mut s.pose.r);
    let mut h = [0.0; 3];
    let mut rt = [0.0; 3];
    if axes(&s.pose, u, &mut h, &mut rt) {
        let target = desired(p, input, &h, &rt);
        respond(&target, &mut s.v);
    }
    let along = if p.slope != 0 { dot(&s.v, &p.grad) } else { 0.0 };
    for ((x, v), up) in s.pose.t.iter_mut().zip(s.v).zip(u) {
        *x += (v + along * up) * dt;
    }
    turn
}

/// The same walk keys (forward, strafe, run, slow, crouch).
pub fn same_motion(a: &Input, b: &Input) -> bool {
    a.fwd == b.fwd && a.strafe == b.strafe && a.run == b.run && a.slow == b.slow && a.crouch == b.crouch
}

/// The input kept for tick `n - back`, None when n is not past `back` or it is not kept.
fn input_back(p: &Slot, n: u64, back: u64) -> Option<&Input> {
    if n > back { input_at(p, n - back) } else { None }
}

/// What the step n-1 -> n teaches: the mouse gains per lag, the lag, the key rates, the speeds, the response.
pub fn learn(p: &mut Slot, was: &Pose, now: &Pose, n: u64, u: &[f64; 3]) {
    let dt = c_api::tick_dt();
    let dpsi = yaw(was, now, u);
    let theta0 = pitch(was, u);
    let theta1 = pitch(now, u);
    let dtheta = theta1 - theta0;
    let edge = if p.pitch_max > 0.9 { p.pitch_max - 0.005 } else { 10.0 };
    let pitch_free = fabs(theta0) < edge && fabs(theta1) < edge;
    p.dpsi = dpsi;
    if fabs(theta1) > p.pitch_max {
        p.pitch_max = fabs(theta1);
    }
    learn_mouse(p, n, dpsi, dtheta, pitch_free);
    learn_lag(p);
    // The gain is X4's rule; ten moved steps that a gain explains set it (and it stays through any rest).
    for axis in 0..2 {
        let f = p.mouse[axis][p.lag as usize];
        if f.moved >= 10.0 && fit_unexplained(&f) < 0.1 {
            p.gain[axis] = fit_gain(&f);
        }
    }
    let Some(input) = input_back(p, n, p.lag as u64).copied() else { return };
    for axis in 0..2 {
        learn_rate(p, axis, n, &input, dt, if axis != 0 { dtheta } else { dpsi }, pitch_free);
    }
    p.rate_last_valid = 1;
    learn_speeds(p, now, n, u, dpsi, &input);
}

/// The mouse fits per lag from this step's turn (steps with key turns near them teach nothing).
fn learn_mouse(p: &mut Slot, n: u64, dpsi: f64, dtheta: f64, pitch_free: bool) {
    for lag in 0..LAGS as u64 {
        let input = if n > lag + STEADY as u64 { input_at(p, n - lag).copied() } else { None };
        let mut keys = input.is_none();
        let mut j = 0u32;
        while !keys && j < quiet_ticks() {
            let q = input_back(p, n, lag + j as u64);
            keys = match q {
                None => true,
                Some(q) => q.turn != 0.0 || q.look != 0.0,
            };
            j += 1;
        }
        if keys {
            continue;
        }
        let input = input.expect("input is there when keys is false");
        fit_add(&mut p.mouse[0][lag as usize], input.mouse[0], dpsi);
        if pitch_free {
            fit_add(&mut p.mouse[1][lag as usize], input.mouse[1], dtheta);
        }
    }
}

/// The lag: the one whose fit leaves least unexplained, switched only for half the rest.
fn learn_lag(p: &mut Slot) {
    let mut best = -1.0;
    let mut current = 0.0;
    let mut at = p.lag;
    let mut ok = true;
    for lag in 0..LAGS as u32 {
        let a = &p.mouse[0][lag as usize];
        let b = &p.mouse[1][lag as usize];
        if a.moved < 10.0 {
            ok = false;
            break;
        }
        let r = fit_unexplained(a) + if b.moved >= 10.0 { fit_unexplained(b) } else { 0.0 };
        if lag == p.lag {
            current = r;
        }
        if best < 0.0 || r < best {
            best = r;
            at = lag;
        }
    }
    if ok && at != p.lag && best < 0.5 * current {
        p.lag = at;
        STATE.lag_switches.bump();
        p.epoch = p.epoch.wrapping_add(1);
        p.err_p = ErrorMean::ZERO;
        p.err_a = ErrorMean::ZERO;
        p.pend = [super::types::Pending::ZERO; PEND];
        p.ready_p = 0;
        p.ready_a = 0;
    }
}

/// The turn and look keys / stick of one axis (the mouse's part taken off once it is fitted).
fn learn_rate(p: &mut Slot, axis: usize, n: u64, input: &Input, dt: f64, turned: f64, pitch_free: bool) {
    let lag = p.lag as u64;
    let key_of = |q: &Input| if axis != 0 { q.look } else { q.turn };
    let u_ = key_of(input);
    let rate = (turned - mouse_gain(p, axis) * input.mouse[axis]) / dt;
    let clean = (input.mouse[axis] == 0.0 || p.mouse[axis][p.lag as usize].moved >= 10.0)
        && (axis == 0 || pitch_free);
    let mut steady =
        clean && p.rate_last_valid != 0 && fabs(rate - p.rate_last[axis]) < 0.03 * fabs(rate) + 0.01;
    let mut changed = false;
    for j in 1..=STEADY as u64 {
        let Some(q) = input_back(p, n, lag + j) else {
            steady = false;
            continue;
        };
        if key_of(q) != u_ {
            steady = false;
            if j <= 3 {
                changed = true;
            }
        }
    }
    if u_ != 0.0 && steady {
        fit_add(&mut p.rate[axis], u_, rate);
    }
    if p.rate_last_valid != 0 && changed && clean {
        // the envelope: up at once, down only with changes near it
        let a = fabs(rate - p.rate_last[axis]) / dt;
        let acc = &mut p.rate_acc[axis];
        if a > *acc {
            *acc = a;
        } else if a > 0.8 * *acc {
            *acc += 0.05 * (a - *acc);
        }
    }
    // The response tick by tick: from a press that began at rest (eight ticks without the key before it), the rate
    // per unit of input at its tick; after the release, how much of the released rate is gone.
    if clean && u_ != 0.0 {
        let mut age = 0u32;
        let mut rest = false;
        while let Some(q) = input_back(p, n, lag + age as u64 + 1) {
            if key_of(q) != u_ {
                rest = true;
                let mut j = 1u64;
                while j <= 8 && rest {
                    let b = input_back(p, n, lag + age as u64 + j);
                    rest = matches!(b, Some(b) if key_of(b) == 0.0);
                    j += 1;
                }
                break;
            }
            age += 1;
            if age as usize >= RESP {
                break;
            }
        }
        if rest {
            resp_add(&mut p.turn_on[axis], &mut p.turn_on_n[axis], age, rate / u_);
        }
    } else if clean {
        let mut since = 0u32;
        let mut was = 0.0;
        while let Some(q) = input_back(p, n, lag + since as u64 + 1) {
            was = key_of(q);
            if was != 0.0 {
                break;
            }
            since += 1;
            if since as usize >= RESP {
                break;
            }
        }
        if was != 0.0 && since == 0 {
            p.rel_rate[axis] = if p.rate_last_valid != 0 { p.rate_last[axis] } else { 0.0 };
        }
        if was != 0.0 && fabs(p.rel_rate[axis]) > 0.3 {
            // while it still turns (once stopped the rest says nothing)
            let sign = if p.rel_rate[axis] > 0.0 { 1.0 } else { -1.0 };
            if sign * rate > 0.02 {
                let gone = fabs(p.rel_rate[axis]) - sign * rate;
                resp_add(&mut p.turn_off[axis], &mut p.turn_off_n[axis], since, gone);
            }
        }
    }
    p.rate_last[axis] = rate;
}

/// The walk's speeds and signs from a steady step.
fn learn_speeds(p: &mut Slot, now: &Pose, n: u64, u: &[f64; 3], dpsi: f64, input: &Input) {
    let mut h = [0.0; 3];
    let mut rt = [0.0; 3];
    if !axes(now, u, &mut h, &mut rt) {
        return;
    }
    let vh = flat(&p.v, u);
    let vh_prev = flat(&p.v_prev, u);
    let mut steady = p.have_v_prev != 0
        && fabs(dpsi) < 0.05
        && p.guard == 0
        && (p.wall_at == 0 || n > p.wall_at + STEADY as u64);
    let mut j = 1u64;
    while steady && j <= STEADY as u64 {
        let q = input_back(p, n, p.lag as u64 + j);
        steady = matches!(q, Some(q) if same_motion(q, input));
        j += 1;
    }
    if !steady {
        return;
    }
    let dv = distance(&vh, &vh_prev);
    let speed_now = sqrt(dot(&vh, &vh));
    if dv < 0.03 * speed_now + 0.02 {
        if input.fwd != 0.0 {
            let c = dot(&vh, &h);
            if fabs(c) > 0.05 {
                speed_fit(p, 0, input, log(fabs(c) / fabs(input.fwd)));
                p.sign[0] += if c * input.fwd > 0.0 { 1.0 } else { -1.0 };
            }
        }
        if input.strafe != 0.0 {
            let c = dot(&vh, &rt);
            if fabs(c) > 0.05 {
                speed_fit(p, 1, input, log(fabs(c) / fabs(input.strafe)));
                p.sign[1] += if c * input.strafe > 0.0 { 1.0 } else { -1.0 };
            }
        }
        for i in 0..2 {
            p.sign[i] = if p.sign[i] > 50.0 {
                50.0
            } else if p.sign[i] < -50.0 {
                -50.0
            } else {
                p.sign[i]
            };
        }
    }
}

/// One check into the error means.
pub fn err_add(e: &mut ErrorMean, model: f64, hold: f64) {
    let a = if e.n < 1.0 / ERR_ALPHA { 1.0 / (e.n + 1.0) } else { ERR_ALPHA };
    e.model += a * (model - e.model);
    e.hold += a * (hold - e.hold);
    e.n += 1.0;
}

/// Ready: the model beats holding (too few checks yet: as it was).
pub fn ready(e: &ErrorMean, was: bool, floor: f64) -> bool {
    if e.n < READY_N { was } else { e.model <= (if was { 0.8 } else { 0.6 }) * e.hold + floor }
}

/// The path that ends at n: its error against holding the camera, counted for readiness COMMIT ticks later.
pub fn check_due(p: &mut Slot, n: u64, now: &Pose) {
    let c = &mut p.checks[(n % super::types::CHECKS as u64) as usize];
    if c.due != n || c.epoch != p.epoch {
        return;
    }
    c.due = 0;
    let c = *c;
    let em = distance(&c.model.t, &now.t);
    let eh = distance(&c.hold.t, &now.t);
    let am = c_api::angle(&c.model.r, &now.r);
    let ah = c_api::angle(&c.hold.r, &now.r);
    p.now_m = em;
    p.now_rad = am;
    let k = (n % PEND as u64) as usize;
    p.pend[k].at = n;
    p.pend[k].guarded = (p.guard > 0) as i32;
    p.pend[k].em = em;
    p.pend[k].eh = eh;
    p.pend[k].am = am;
    p.pend[k].ah = ah;
}

/// The check due COMMIT ticks ago into the error means, unless a guard came near it.
pub fn commit(p: &mut Slot, n: u64) {
    if n <= COMMIT {
        return;
    }
    let at = n - COMMIT;
    let k = (at % PEND as u64) as usize;
    if p.pend[k].at != at {
        return;
    }
    p.pend[k].at = 0;
    if p.pend[k].guarded != 0 || (p.guard_at != 0 && p.guard_at.wrapping_add(STUCK_TICKS as u64 + 1) >= at) {
        return; // a guard since at-4
    }
    let em = p.pend[k].em;
    let am = p.pend[k].am;
    let eh = p.pend[k].eh;
    let ah = p.pend[k].ah;
    err_add(&mut p.err_p, em, eh);
    err_add(&mut p.err_a, am, ah);
    p.ready_p = ready(&p.err_p, p.ready_p != 0, 0.002) as i32;
    p.ready_a = ready(&p.err_a, p.ready_a != 0, 2e-4) as i32; // from the first steps on foot: X4's mouse rule
    STATE.checked.bump();
    STATE.err_m_sum.set(STATE.err_m_sum.get() + em);
    STATE.err_rad_sum.set(STATE.err_rad_sum.get() + am);
    if em > STATE.err_m_max.get() {
        STATE.err_m_max.set(em);
    }
    if am > STATE.err_rad_max.get() {
        STATE.err_rad_max.set(am);
    }
}

/// The path starts again (counted by reason).
pub fn reset(p: &mut Slot, why: u32) {
    p.spread = super::types::Spread::ZERO;
    STATE.resets.bump_at(why as usize);
    p.epoch = p.epoch.wrapping_add(1);
    p.path_valid = 0;
    p.lead = 0.0;
    p.cp = [0.0; 3];
    p.cr = [0.0; 3];
    p.have_v = 0;
    p.have_v_prev = 0;
    p.have_motion = 0;
    p.slope = 0;
    p.have_want = 0;
    p.stuck = 0;
    p.v_un = 0.0;
    p.rate_last_valid = 0;
    p.grad = [0.0; 3];
}
