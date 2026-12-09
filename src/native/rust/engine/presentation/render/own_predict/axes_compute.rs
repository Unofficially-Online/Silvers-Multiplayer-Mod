//! The response model of each axis: the next velocity from the previous one and the channels, fitted on each
//! authoritative tick, with outliers refused and an envelope of the changes seen (the C's float order).
use super::c_api;
use super::squares_compute::{dot, gain, init};
use super::types::{
    AXES, AXIS_DIM, AxisModel, BETTER, CHANNELS, ENVELOPE_DECAY, ENVELOPE_GROWTH, ENVELOPE_MARGIN, FAST,
    MOVED, OUTLIER, READY, REFUSING, SATURATED, SLOW, UNEXPLAINED,
};

/// The noise floor of an axis: linear (m/s) for 0..2, angular (rad/s) for 3..5 (opred_noise).
pub fn noise(axis: u32) -> f64 {
    if axis < 3 { c_api::LINEAR_NOISE } else { c_api::ANGULAR_NOISE }
}

/// The model zeroed, P at its start, the prior constant velocity (opred_axis_reset).
pub fn reset(a: &mut AxisModel) {
    a.w = [0.0; AXIS_DIM];
    a.err_model = 0.0;
    a.err_hold = 0.0;
    a.err_fast = 0.0;
    a.envelope = [0.0; 2];
    a.refusing = 0.0;
    a.samples = 0;
    a.refused = 0;
    a.saturated = 0;
    init(&mut a.p, AXIS_DIM);
    a.w[0] = 1.0;
}

/// The model's input: the previous velocity, the channels, a constant 1 (opred_axis_input).
fn input(v_prev: f64, u: &[f64; CHANNELS]) -> [f64; AXIS_DIM] {
    let mut x = [0.0f64; AXIS_DIM];
    x[0] = v_prev;
    x[1..=CHANNELS].copy_from_slice(u);
    x[AXIS_DIM - 1] = 1.0;
    x
}

/// The model is used: enough samples and its error below BETTER times holding's (opred_axis_ready).
pub fn ready(a: &AxisModel) -> bool {
    a.samples >= READY && a.err_model < BETTER * a.err_hold
}

/// The model's next velocity as a prediction uses it: the hold weight in [0,1], the change within the envelope
/// (opred_axis_predict). A non-finite answer is returned as it is.
pub fn predict(a: &AxisModel, v: f64, u: &[f64; CHANNELS]) -> f64 {
    let mut w = a.w;
    // C's two comparisons: NaN and -0.0 stay as they are, as with clamp.
    w[0] = w[0].clamp(0.0, 1.0);
    let x = input(v, u);
    let mut next = dot(&w, &x, AXIS_DIM);
    let up = if a.envelope[0] > 0.0 { a.envelope[0] } else { a.envelope[1] };
    let down = if a.envelope[1] > 0.0 { a.envelope[1] } else { a.envelope[0] };
    if !next.is_finite() {
        return next;
    }
    if up > 0.0 && next > v + ENVELOPE_MARGIN * up {
        next = v + ENVELOPE_MARGIN * up;
    }
    if down > 0.0 && next < v - ENVELOPE_MARGIN * down {
        next = v - ENVELOPE_MARGIN * down;
    }
    next
}

/// One authoritative tick of the axis: v_prev and the channels gave v_now; an impulse the controls did not cause
/// is refused, a change at the envelope left to the clamp (opred_axis_learn).
pub fn learn(
    a: &mut AxisModel,
    axis: u32,
    v_prev: f64,
    u_prev: &[f64; CHANNELS],
    u: &[f64; CHANNELS],
    v_now: f64,
) {
    if !v_prev.is_finite() || !v_now.is_finite() {
        a.refused += 1;
        return;
    }
    let x = input(v_prev, u);
    let mut k = [0.0f64; AXIS_DIM];
    // e: the linear fit's residual; p: the error of the prediction as made (clamped), which decides readiness.
    let e = v_now - dot(&a.w, &x, AXIS_DIM);
    let p = v_now - predict(a, v_prev, u);
    let hold = v_now - v_prev;
    let noise = noise(axis);
    if !e.is_finite() || !p.is_finite() {
        a.refused += 1;
        return;
    }
    let changed = (0..CHANNELS).any(|c| (u[c] - u_prev[c]).abs() > MOVED);
    let mut scale = if a.err_fast > a.err_model { a.err_fast } else { a.err_model };
    if scale < noise * noise {
        scale = noise * noise;
    }
    let outlier = ready(a)
        && !changed
        && a.refusing < REFUSING
        && p * p > OUTLIER * scale
        && p * p > UNEXPLAINED * hold * hold;
    a.refusing += FAST * ((if outlier { 1.0 } else { 0.0 }) - a.refusing);
    if outlier {
        a.refused += 1;
        return;
    }
    a.err_model += SLOW * (p * p - a.err_model);
    a.err_hold += SLOW * (hold * hold - a.err_hold);
    a.err_fast += FAST * (p * p - a.err_fast);
    // A change at the envelope is the acceleration limit: the linear fit leaves it to the clamp.
    let side = usize::from(hold < 0.0);
    let established = a.samples >= READY && a.envelope[side] > noise;
    let saturated = a.envelope[side] > noise && hold.abs() >= SATURATED * a.envelope[side];
    // The envelope follows the changes seen; once established it grows by half at most per step.
    let grown = if established { ENVELOPE_GROWTH * a.envelope[side] } else { hold.abs() };
    a.envelope[0] *= ENVELOPE_DECAY;
    a.envelope[1] *= ENVELOPE_DECAY;
    if hold.abs() > a.envelope[side] {
        a.envelope[side] = if hold.abs() < grown { hold.abs() } else { grown };
    }
    if saturated {
        a.saturated += 1;
        return;
    }
    if !gain(&mut a.p, AXIS_DIM, &x, &mut k) {
        return;
    }
    for (w, gain) in a.w.iter_mut().zip(&k) {
        *w += gain * e;
    }
    a.samples += 1;
}

/// One step of every axis: the model where ready, else the velocity held; `model` false forces constant velocity
/// (flight control off); a non-finite prediction is counted into `nonfinite` and skipped (opred_axes_step).
pub fn axes_step(
    axes: &[AxisModel; AXES],
    model: bool,
    v: &mut [f64; AXES],
    u: &[f64; CHANNELS],
    nonfinite: Option<&mut u64>,
) {
    let mut nonfinite = nonfinite;
    for i in 0..AXES {
        if !model || !ready(&axes[i]) {
            continue;
        }
        let next = predict(&axes[i], v[i], u);
        if !next.is_finite() {
            if let Some(count) = nonfinite.as_deref_mut() {
                *count += 1;
            }
            continue;
        }
        v[i] = next;
    }
}
