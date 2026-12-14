//! The model run (model.h): one step of the rates toward the targets, and h steps of a pose.
use super::c_api;
use super::model_fit::axis_ready;
use super::pose_measure::advance;
use super::types::{AXES, Model, Pose};

/// predict_step: the rates one step toward the targets raw (an axis not fitted keeps its rate; no gain sample:
/// limit-only, reaching a target within one step; an unseen direction borrows the other direction's limit).
pub fn step(m: &Model, v: &mut [f64; AXES], raw: &[f64; AXES]) {
    for i in 0..AXES {
        if !axis_ready(m, i) {
            continue; // constant velocity until fitted
        }
        let gain = if m.gain[i] > 0.0 { m.gain[i] } else { 1.0 };
        let up = if m.up[i] > 0.0 { m.up[i] } else { m.down[i] };
        let down = if m.down[i] > 0.0 { m.down[i] } else { m.up[i] };
        let mut dv = gain * (f64::from(m.sign[i]) * raw[i] - v[i]);
        if dv > up {
            dv = up;
        }
        if dv < -down {
            dv = -down;
        }
        v[i] += dv;
    }
}

/// predict_run: `raw.len()` steps from (base, rates), raw[k] the k-th step's targets: the pose reached and the
/// rates at the end.
pub fn run(m: &Model, base: &Pose, rates: &[f64; AXES], raw: &[[f64; AXES]]) -> (Pose, [f64; AXES]) {
    let mut out = *base;
    let mut v = *rates;
    for targets in raw {
        step(m, &mut v, targets);
        advance(&mut out, &v, c_api::tick_dt());
    }
    (out, v)
}
