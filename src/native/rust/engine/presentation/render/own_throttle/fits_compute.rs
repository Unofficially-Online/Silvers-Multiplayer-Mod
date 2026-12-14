//! The fits of X4's step sizes: recursive least squares with forgetting, and the features of the key, the wheel
//! and the axis. Every operation in C's order and width (the prove pass compares `learn` and `eval` bit for bit).
use super::c_api;
use super::types::{DIM, FAST, Fit, LAMBDA, P_TRACE, P0, READY_SAMPLES};

/// A fit of zeros with the prior on the first `n` diagonal entries (othr_fit_reset).
pub fn reset(n: usize) -> Fit {
    let mut fit = Fit::ZEROED;
    for i in 0..n {
        fit.p[i * DIM + i] = P0;
    }
    fit
}

/// The fit's step for the features `x` (othr_fit_eval: own_predict's dot product).
pub fn eval(fit: &Fit, x: &[f64; DIM]) -> f64 {
    c_api::dot(&fit.w, x)
}

/// The fit answers: enough samples and an error a hundredth of holding's (othr_fit_ready).
pub fn ready(fit: &Fit) -> bool {
    fit.samples >= READY_SAMPLES && fit.err <= 0.01 * fit.base
}

/// One sample: `y` against `x` (the unused dimensions zero); `hold` = what holding the setpoint would have missed by
/// (othr_fit_learn). A non-finite input leaves the fit as it was.
#[allow(clippy::needless_range_loop)] // C's indices, C's order of operations
pub fn learn(fit: &mut Fit, n: usize, x: &[f64; DIM], y: f64, hold: f64) {
    if !y.is_finite() || !hold.is_finite() {
        return;
    }
    if x[..n].iter().any(|v| !v.is_finite()) {
        return;
    }
    let e = y - eval(fit, x);
    fit.err += FAST * (e * e - fit.err);
    fit.base += FAST * (hold * hold - fit.base);
    let mut px = [0.0f64; DIM];
    let mut k = [0.0f64; DIM];
    let mut trace = 0.0f64;
    for i in 0..n {
        trace += fit.p[i * DIM + i];
    }
    let lambda = if trace > P_TRACE { 1.0 } else { LAMBDA };
    let mut den = lambda;
    for i in 0..n {
        let mut s = 0.0f64;
        for j in 0..n {
            s += fit.p[i * DIM + j] * x[j];
        }
        px[i] = s;
        den += x[i] * s;
    }
    if !den.is_finite() || den <= 1e-12 {
        return;
    }
    for i in 0..n {
        k[i] = px[i] / den;
    }
    for i in 0..n {
        for j in i..n {
            let v = (fit.p[i * DIM + j] - k[i] * px[j]) / lambda;
            fit.p[j * DIM + i] = v;
            fit.p[i * DIM + j] = v;
        }
    }
    for i in 0..n {
        fit.w[i] += k[i] * e;
    }
    fit.samples = fit.samples.wrapping_add(1);
}

/// The key's features: 1, |ramp base|, |setpoint|, their product (othr_key_x).
pub fn key_features(m: f64, s: f64) -> [f64; DIM] {
    [1.0, m.abs(), s.abs(), m.abs() * s.abs()]
}

/// The wheel's features: 1, |setpoint|, setpoint squared (othr_wheel_x).
pub fn wheel_features(s: f64) -> [f64; DIM] {
    [1.0, s.abs(), s * s, 0.0]
}

/// The axis's features: the axis value and 1 (othr_axis_x).
pub fn axis_features(v: f64) -> [f64; DIM] {
    [v, 1.0, 0.0, 0.0]
}
