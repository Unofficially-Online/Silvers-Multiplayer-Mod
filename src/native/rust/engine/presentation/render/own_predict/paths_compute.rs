//! The paths of every axis and the predicted runs (constant velocity, the axis models, the rate models or the
//! chosen one per axis), their h-step scores, and the commands of the next steps.
use core::ffi::{c_int, c_uint};

use x4::math;

use super::c_api;
use super::record::Record;
use super::slot::{Entry, Pose, Slot};
use super::state::STATE;
use super::types::{
    AXES, CHANNELS, FEATURES, HORIZON_MAX, HORIZON_STEPS, PATH_CHOSEN, PATH_DEAD, PATH_RATE, RATE_SCORE,
    RING, RUN_STEP_MIN, TOLD_ANGLE, TOLD_RATE,
};
use super::{axes_compute, command_compute, held_compute, rates_compute, records_find};

/// Where a run starts: the pose, the body rates and their last changes (None: zero).
pub struct RunStart<'a> {
    /// The pose.
    pub pose: &'a Pose,
    /// The body rates.
    pub v: &'a [f64; AXES],
    /// The rate models' last change per axis (None: zero).
    pub dv: Option<&'a [f64; AXES]>,
}

/// What a run answers besides the pose, each optional as in C.
pub struct RunEnds<'a> {
    /// The body rates at the end.
    pub v: Option<&'a mut [f64; AXES]>,
    /// The last change per axis at the end.
    pub dv: Option<&'a mut [f64; AXES]>,
    /// The displacement per axis (the rates times the time).
    pub disp: Option<&'a mut [f64; AXES]>,
    /// Counts the non-finite steps refused.
    pub nonfinite: Option<&'a mut u64>,
}

/// One step of every axis on `path` (C's opred_path_step): the rate model where it is used, else the axis model
/// where ready, else constant velocity; a non-finite answer keeps the axis and is counted.
pub fn path_step(
    p: &Slot,
    path: c_int,
    v: &mut [f64; AXES],
    dv: &mut [f64; AXES],
    u: &[f64; CHANNELS],
    mut nonfinite: Option<&mut u64>,
) {
    if path == PATH_DEAD {
        return;
    }
    for i in 0..AXES {
        let rate = if path == PATH_RATE {
            rates_compute::ready(&p.rate[i])
        } else if path == PATH_CHOSEN {
            rates_compute::usable(&p.rate[i])
        } else {
            false
        };
        let mut next = v[i];
        let mut d = dv[i];
        if rate {
            next = rates_compute::step(&p.rate[i], v[i], &mut d, u);
        } else if axes_compute::ready(&p.axis[i]) {
            next = axes_compute::predict(&p.axis[i], v[i], u);
            d = next - v[i];
        }
        if !next.is_finite() || !d.is_finite() {
            if let Some(count) = nonfinite.as_deref_mut() {
                *count += 1;
            }
            continue;
        }
        v[i] = next;
        dv[i] = d;
    }
}

/// `steps` (fractional) steps from `start` into `out` (C's opred_run): step k applies u[k] (the last repeats) and
/// lasts as the session's step run_from + 1 + k will (0: as now); a partial step moves a fraction of both.
pub fn run(
    p: &Slot,
    path: c_int,
    start: &RunStart,
    u: &[[f64; CHANNELS]],
    steps: f64,
    out: &mut Pose,
    ends: RunEnds,
) {
    let RunEnds { v: v_out, dv: dv_out, mut disp, mut nonfinite } = ends;
    *out = *start.pose;
    let mut v = *start.v;
    let mut dv = start.dv.copied().unwrap_or([0.0; AXES]);
    if let Some(disp) = disp.as_deref_mut() {
        *disp = [0.0; AXES];
    }
    let mut steps = steps;
    let mut k: u32 = 0;
    while steps > RUN_STEP_MIN && k < HORIZON_MAX + 2 {
        let f = if steps >= 1.0 { 1.0 } else { steps };
        let mut next = v;
        let mut d = dv;
        let run_from = STATE.run_from.get();
        let dt =
            if run_from != 0 { c_api::tick_dt_at(run_from + 1 + u64::from(k)) } else { c_api::tick_dt() };
        if !u.is_empty() {
            let row = (k as usize).min(u.len() - 1);
            path_step(p, path, &mut next, &mut d, &u[row], nonfinite.as_deref_mut());
        }
        for i in 0..AXES {
            v[i] += f * (next[i] - v[i]);
            dv[i] = d[i];
            if let Some(disp) = disp.as_deref_mut() {
                disp[i] += v[i] * f * dt;
            }
        }
        c_api::advance(out, &v, f * dt);
        steps -= f;
        k += 1;
    }
    if let Some(v_out) = v_out {
        *v_out = v;
    }
    if let Some(dv_out) = dv_out {
        *dv_out = dv;
    }
}

/// The h-step scores (C's opred_rate_score): when the step a prediction was made for arrives, each candidate's
/// displacement per axis against the simulated one (the rates of the h steps since, all authoritative).
pub fn rate_score(p: &mut Slot, now: &Entry) {
    if now.disp_valid == 0
        || now.predicted == 0
        || now.made + u64::from(STATE.arming.horizon.get()) != now.tick
    {
        return;
    }
    let mut actual = [0.0; AXES];
    let mut t = now.made + 1;
    while t <= now.tick {
        let e = &p.ring[(t % RING as u64) as usize];
        if e.tick != t || e.rates_valid == 0 {
            return;
        }
        for i in 0..AXES {
            actual[i] += e.rates[i] * c_api::tick_dt();
        }
        t += 1;
    }
    let made = p.ring[(now.made % RING as u64) as usize];
    let turns = STATE.turns_rule.get() != 0;
    if turns && (made.tick != now.made || made.rates_valid == 0 || made.autopilot != now.autopilot) {
        return;
    }
    for i in 0..AXES {
        let ap = turns && now.autopilot != 0;
        if turns && !ap && i >= 3 {
            let (a, b, c) = (now.disp[0][i], now.disp[1][i], now.disp[2][i]);
            let spread = a.max(b.max(c)) - a.min(b.min(c));
            let told_by_angle = spread > TOLD_ANGLE;
            let told_by_rate = math::fabs(now.rates[i] - made.rates[i]) > TOLD_RATE;
            if !told_by_angle && !told_by_rate {
                continue;
            }
        }
        let r = &mut p.rate[i];
        let err = if ap { &mut r.ap_err } else { &mut r.err };
        for k in 0..3 {
            let d = now.disp[k][i] - actual[i];
            if d.is_finite() {
                err[k] += RATE_SCORE * (d * d - err[k]);
            }
        }
        if ap {
            r.ap_checks += 1;
        } else {
            r.checks += 1;
        }
    }
}

/// The commands of the next `h` steps into `u` (u[k] applies at tick+1+k) and how many records were missing
/// (C's opred_future); the own slot's throttle from own_throttle's join where it covers them.
pub fn future(
    p: &Slot,
    slot: c_uint,
    tick: u64,
    h: c_uint,
    u_now: &[f64; CHANNELS],
    u: &mut [[f64; CHANNELS]],
) -> c_uint {
    let mut held = p.held;
    let mut phi = [0.0; FEATURES];
    let mut throttle = [0.0; HORIZON_STEPS];
    let mut missing: c_uint = 0;
    let throttles = if p.own != 0 {
        match STATE.joins.throttle_path.get() {
            Some(path) if h <= HORIZON_MAX => c_api::throttle_path_call(path, slot, tick, h, &mut throttle),
            _ => 0,
        }
    } else {
        0
    };
    let mut prev = *u_now;
    for k in 0..h as usize {
        let mut record = Record::ZERO;
        if records_find::pending(slot, p.own != 0, tick + 1 + k as u64, Some(&mut record)) {
            held_compute::fold(&mut held, &record, None, None);
        } else {
            // Held: the same controls, the same cursor.
            missing += 1;
        }
        held_compute::features(&held, &mut phi);
        command_compute::step(&p.command, &prev, &phi, &mut u[k]);
        if (k as c_uint) < throttles {
            // The smoothed throttle by the setpoint's own rules.
            u[k][3] = throttle[k];
        }
        prev = u[k];
    }
    missing
}
