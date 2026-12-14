//! The per-axis response model (model.h), fitted from the ship's own driven steps: a change near the limit
//! estimate fits the limit (rise fast, settle slowly), any other fits the gain (exponential mean); implausible
//! samples are not fitted.
use x4::math::{fabs, isfinite};

use super::c_api;
use super::types::{
    ANGULAR_NOISE, AXES, GAIN_ALPHA, LINEAR_NOISE, MIN_SAMPLES, Model, OVERSHOOT, RISE, Record, SATURATED,
    SETTLE,
};

/// predict_model_reset: all zero, every sign 1.
pub fn reset(m: &mut Model) {
    *m = Model::default();
    m.sign = [1; AXES];
}

/// predict_axis_reset: axis i's gain, limits and samples from 0 (its correlation and refusals stay).
fn axis_reset(m: &mut Model, i: usize) {
    m.gain[i] = 0.0;
    m.up[i] = 0.0;
    m.down[i] = 0.0;
    m.samples[i] = 0;
}

/// predict_targets: a record as the six raw Steering targets in model axis order (linear x y z, then the
/// angular solver axes pitch, yaw, roll).
pub fn targets(r: &Record, limits: &[f32; 8]) -> [f64; AXES] {
    let mut out = [0.0; AXES];
    for i in 0..3 {
        out[i] = f64::from(c_api::target(r, limits, 1, i as u32));
        out[3 + i] = f64::from(c_api::target(r, limits, 0, i as u32));
    }
    out
}

/// predict_noise: an axis' noise floor.
fn noise(axis: usize) -> f64 {
    if axis < 3 { LINEAR_NOISE } else { ANGULAR_NOISE }
}

/// predict_calibrate: one driven tick, v_prev -> v_now under the targets raw.
pub fn calibrate(m: &mut Model, v_prev: &[f64; AXES], v_now: &[f64; AXES], raw: &[f64; AXES]) {
    for i in 0..AXES {
        let dv = v_now[i] - v_prev[i];
        let noise = noise(i);
        if !isfinite(dv) || !isfinite(raw[i]) || !isfinite(v_prev[i]) {
            m.refused[i] += 1;
            continue;
        }
        if fabs(raw[i]) > noise && fabs(dv) > noise {
            m.corr[i] += raw[i] * dv;
            let sign = if m.corr[i] < 0.0 { -1 } else { 1 };
            if sign != m.sign[i] && fabs(m.corr[i]) > noise * noise * f64::from(MIN_SAMPLES) {
                m.sign[i] = sign;
                axis_reset(m, i);
                m.flips += 1;
            }
        }
        let e = f64::from(m.sign[i]) * raw[i] - v_prev[i];
        if fabs(e) < 4.0 * noise {
            continue; // no information
        }
        let ratio = dv / e;
        if ratio <= 0.0 || ratio > OVERSHOOT {
            m.refused[i] += 1; // external force or another controller
            continue;
        }
        let change = fabs(dv);
        let limit = if dv > 0.0 { &mut m.up[i] } else { &mut m.down[i] };
        if change >= SATURATED * *limit {
            *limit = if *limit == 0.0 {
                change
            } else {
                *limit + (if change > *limit { RISE } else { SETTLE }) * (change - *limit)
            };
        } else {
            m.gain[i] = if m.gain[i] == 0.0 { ratio } else { m.gain[i] + GAIN_ALPHA * (ratio - m.gain[i]) };
        }
        m.samples[i] += 1;
    }
}

/// predict_axis_ready: axis i has its samples and a limit.
pub fn axis_ready(m: &Model, i: usize) -> bool {
    m.samples[i] >= u64::from(MIN_SAMPLES) && (m.up[i] > 0.0 || m.down[i] > 0.0)
}
