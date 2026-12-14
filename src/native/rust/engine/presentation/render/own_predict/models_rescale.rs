//! The models at a step-rate switch (rows.h's opred_rate_switched): the dynamic step rate (core/tick_rate.h)
//! switched from from_hz to to_hz at a step boundary (main thread, before the step's FrameTick); every slot's
//! per-step values go to the new step, f = new dt / old dt. The axis model v' = a v + b u + c becomes a^f with the
//! same fixed point ((b, c) scaled by (1 - a^f) / (1 - a)); the rate model's step dv = w0 dv_prev + w1 (target -
//! v) takes w0^f and 1 - (1 - w1)^f; the envelopes and the last step's change scale by f. Rates (per second) and
//! poses stay; the fits go on from there.
use core::ffi::c_uint;

use x4::math;

use super::state::STATE;
use super::types::{AXES, AXIS_DIM};

/// Rescales every slot's axis and rate models from a step of `from_hz` to one of `to_hz` (opred_rate_switched).
pub fn rate_switched(from_hz: c_uint, to_hz: c_uint) {
    if from_hz == 0 || to_hz == 0 || from_hz == to_hz {
        return;
    }
    let f = f64::from(from_hz) / f64::from(to_hz);
    STATE.slots.with_mut(|slots| {
        for p in slots.iter_mut() {
            for i in 0..AXES {
                let a = &mut p.axis[i];
                let a0 = a.w[0];
                if a0 > 0.0 && a0 < 1.0 {
                    let a1 = math::pow(a0, f);
                    let k = (1.0 - a1) / (1.0 - a0);
                    a.w[0] = a1;
                    for j in 1..AXIS_DIM {
                        a.w[j] *= k;
                    }
                }
                a.envelope[0] *= f;
                a.envelope[1] *= f;
                let r = &mut p.rate[i];
                if r.w[0] > 0.0 && r.w[0] < 1.0 {
                    r.w[0] = math::pow(r.w[0], f);
                }
                if r.w[1] > 0.0 && r.w[1] < 1.0 {
                    r.w[1] = 1.0 - math::pow(1.0 - r.w[1], f);
                }
                r.envelope[0] *= f;
                r.envelope[1] *= f;
                p.end_dv[i] *= f;
            }
        }
    });
}
