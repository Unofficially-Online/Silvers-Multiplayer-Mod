//! The rate model of each axis: the rate X4 steers the axis to, and the step towards it, fitted on authoritative
//! ticks inside the envelope of the changes seen (the C's float operations and order).
use super::axes_compute::noise;
use super::squares_compute::{gain, init};
use super::types::{
    BETTER, CHANNELS, ENVELOPE_DECAY, ENVELOPE_GROWTH, MOVED, P0, RATE_DIM, RATE_P0, RATE_STEP_P0,
    RATE_STEP_PRIOR, RATE_STILL, READY, RateModel, SATURATED,
};

/// The model zeroed, both P at their start scaled to the rate model's, the step's prior weights (opred_rate_reset).
pub fn reset(r: &mut RateModel) {
    r.g = [0.0; RATE_DIM];
    r.w = [0.0; 2];
    r.envelope = [0.0; 2];
    r.err = [0.0; 3];
    r.steady = 0;
    r.fitted = 0;
    r.checks = 0;
    r.used = 0;
    r.ap = 0;
    r.pad = 0;
    r.ap_err = [0.0; 3];
    r.ap_checks = 0;
    init(&mut r.pg, RATE_DIM);
    init(&mut r.pw, 2);
    for v in r.pg.iter_mut() {
        *v *= RATE_P0 / P0;
    }
    for v in r.pw.iter_mut() {
        *v *= RATE_STEP_P0 / P0;
    }
    r.w = RATE_STEP_PRIOR;
}

/// The rate X4 steers the axis to under the channels u: G[CHANNELS] plus G[c] u[c] in channel order
/// (opred_rate_target).
pub fn target(r: &RateModel, u: &[f64; CHANNELS]) -> f64 {
    let mut t = r.g[CHANNELS];
    for (g, uc) in r.g[..CHANNELS].iter().zip(u) {
        t += g * uc;
    }
    t
}

/// The model may step: enough steady and fitted samples (opred_rate_ready).
pub fn ready(r: &RateModel) -> bool {
    r.steady >= READY && r.fitted >= READY
}

/// The model draws: ready, scored on enough predictions, better over the horizon than the axis model and than
/// constant velocity; the autopilot's own scores while it flies (opred_rate_use).
pub fn usable(r: &RateModel) -> bool {
    let err = if r.ap != 0 { &r.ap_err } else { &r.err };
    ready(r)
        && (if r.ap != 0 { r.ap_checks } else { r.checks }) >= READY
        && err[1] < err[0]
        && err[1] < BETTER * err[2]
}

/// One step: the next rate from (v, dv) under u, the change within the envelope; dv becomes this step's change
/// (opred_rate_step).
pub fn step(r: &RateModel, v: f64, dv: &mut f64, u: &[f64; CHANNELS]) -> f64 {
    let mut d = r.w[0] * *dv + r.w[1] * (target(r, u) - v);
    let up = if r.envelope[0] > 0.0 { r.envelope[0] } else { r.envelope[1] };
    let down = if r.envelope[1] > 0.0 { r.envelope[1] } else { r.envelope[0] };
    if up > 0.0 && d > up {
        d = up;
    }
    if down > 0.0 && d < -down {
        d = -down;
    }
    *dv = d;
    v + d
}

/// The rates and channels of the last three authoritative ticks (v2 = v(t-2), v1, v0 = v(t); the same for u).
pub struct Ticks<'a> {
    /// The rate two ticks ago.
    pub v2: f64,
    /// The rate one tick ago.
    pub v1: f64,
    /// The rate now.
    pub v0: f64,
    /// The channels two ticks ago.
    pub u2: &'a [f64; CHANNELS],
    /// The channels one tick ago.
    pub u1: &'a [f64; CHANNELS],
    /// The channels now.
    pub u0: &'a [f64; CHANNELS],
}

/// One authoritative tick of the axis: the envelope follows the change, a steady tick fits the target, a step
/// inside the envelope fits the step (opred_rate_learn).
pub fn learn(r: &mut RateModel, axis: u32, t: &Ticks<'_>) {
    let noise = noise(axis);
    let dv = t.v0 - t.v1;
    let dvp = t.v1 - t.v2;
    if !dv.is_finite() || !dvp.is_finite() {
        return;
    }
    let side = usize::from(dv < 0.0);
    r.envelope[0] *= ENVELOPE_DECAY;
    r.envelope[1] *= ENVELOPE_DECAY;
    if dv.abs() > r.envelope[side] {
        r.envelope[side] = if r.fitted < READY || dv.abs() < ENVELOPE_GROWTH * r.envelope[side] {
            dv.abs()
        } else {
            ENVELOPE_GROWTH * r.envelope[side]
        };
    }
    let held =
        (0..CHANNELS).all(|c| !((t.u0[c] - t.u1[c]).abs() > MOVED || (t.u1[c] - t.u2[c]).abs() > MOVED));
    let still = (2.0 * noise).max(RATE_STILL * t.v0.abs());
    let mut x = [0.0f64; RATE_DIM];
    let mut k = [0.0f64; RATE_DIM];
    if held && dv.abs() < still && dvp.abs() < still {
        x[..CHANNELS].copy_from_slice(t.u0);
        x[CHANNELS] = 1.0;
        let e = t.v0 - target(r, t.u0);
        if e.is_finite() && gain(&mut r.pg, RATE_DIM, &x, &mut k) {
            for (g, gain) in r.g.iter_mut().zip(&k) {
                *g += gain * e;
            }
            r.steady += 1;
        }
    }
    if r.steady < READY {
        return;
    }
    let e = target(r, t.u0) - t.v1;
    let saturated = r.envelope[side] > noise && dv.abs() >= SATURATED * r.envelope[side];
    let moved = e.abs() > noise || dvp.abs() > noise;
    if saturated || !moved {
        return;
    }
    x[0] = dvp;
    x[1] = e;
    let residual = dv - r.w[0] * dvp - r.w[1] * e;
    if residual.is_finite() && gain(&mut r.pw, 2, &x[..2], &mut k[..2]) {
        r.w[0] += k[0] * residual;
        r.w[1] += k[1] * residual;
        r.fitted += 1;
    }
}
