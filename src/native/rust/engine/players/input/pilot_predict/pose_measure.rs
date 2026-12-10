//! Poses (pose.h): the distance of two, a pose from a bank's floats, the rates between two poses and a pose
//! advanced by rates.
use x4::math::{fabs, isfinite, sqrt};

use super::rotation_compose::{dot3, exp, log, mul, mul_transposed, orthonormalize};
use super::types::{AXES, Pose};

/// predict_distance: the distance of two poses' places.
pub fn distance(a: &Pose, b: &Pose) -> f64 {
    let d = [a.p[0] - b.p[0], a.p[1] - b.p[1], a.p[2] - b.p[2]];
    sqrt(dot3(&d, &d))
}

/// predict_pose_from_bank: a bank's first four float vectors (place, then the three axes) as a pose; false when a
/// float is not finite (out untouched) or the axes are not orthonormal within 2e-3 (out written all the same).
pub fn from_bank(bank: &[f32; 16], out: &mut Pose) -> bool {
    for (i, value) in bank.iter().enumerate() {
        if i & 3 != 3 && !isfinite(f64::from(*value)) {
            return false;
        }
    }
    for i in 0..3 {
        out.p[i] = f64::from(bank[i]);
        for j in 0..3 {
            out.r[3 * i + j] = f64::from(bank[4 * (i + 1) + j]);
        }
    }
    for i in 0..3 {
        let row = &out.r[3 * i..3 * i + 3];
        if fabs(dot3(row, row) - 1.0) > 2e-3 {
            return false;
        }
        for j in i + 1..3 {
            if fabs(dot3(row, &out.r[3 * j..3 * j + 3])) > 2e-3 {
                return false;
            }
        }
    }
    true
}

/// predict_rates: the local linear and angular rates that take `from` to `to` in dt.
pub fn rates(from: &Pose, to: &Pose, dt: f64) -> [f64; AXES] {
    let d = [to.p[0] - from.p[0], to.p[1] - from.p[1], to.p[2] - from.p[2]];
    let w = log(&mul_transposed(&to.r, &from.r));
    core::array::from_fn(|i| if i < 3 { dot3(&d, &from.r[3 * i..]) / dt } else { w[i - 3] / dt })
}

/// predict_advance: the pose moved by the local rates v for dt, its rotation re-orthonormalised.
pub fn advance(pose: &mut Pose, v: &[f64; AXES], dt: f64) {
    let w = [v[3] * dt, v[4] * dt, v[5] * dt];
    for i in 0..3 {
        pose.p[i] += (v[0] * pose.r[i] + v[1] * pose.r[3 + i] + v[2] * pose.r[6 + i]) * dt;
    }
    pose.r = mul(&exp(&w), &pose.r);
    orthonormalize(&mut pose.r);
}
