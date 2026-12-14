//! Display smoothing (display.h): the correction that decays with tau, applied to a pose; the error statistics.
use x4::math::sqrt;

use super::rotation_compose::{dot3, exp, log, mul, mul_transposed};
use super::types::{BUCKETS, Offset, Pose, SNAP_ANGLE, SNAP_POSITION, Stat};

/// predict_offset_apply: the pose moved by the correction (translation added, rotation applied in front).
pub fn offset_apply(pose: &Pose, c: &Offset) -> Pose {
    let mut out = *pose;
    for i in 0..3 {
        out.p[i] += c.p[i];
    }
    out.r = mul(&exp(&c.r), &out.r);
    out
}

/// predict_smooth: correction = lambda (correction + jump from `next` to the previous path's continuation); a
/// jump beyond the snap bounds (teleport, zone change, mispredicted impulse) clears it instead (true).
pub fn smooth(c: &mut Offset, continuation: &Pose, next: &Pose, lambda: f64) -> bool {
    let d: [f64; 3] = core::array::from_fn(|i| continuation.p[i] - next.p[i]);
    let w = log(&mul_transposed(&continuation.r, &next.r));
    for i in 0..3 {
        c.p[i] = lambda * (c.p[i] + d[i]);
        c.r[i] = lambda * (c.r[i] + w[i]);
    }
    if sqrt(dot3(&c.p, &c.p)) > SNAP_POSITION || sqrt(dot3(&c.r, &c.r)) > SNAP_ANGLE {
        *c = Offset::default();
        return true;
    }
    false
}

/// predict_stat_add: one value into a statistic, its bucket by the edges.
pub fn stat_add(s: &mut Stat, value: f64, edges: &[f64; BUCKETS - 1]) {
    let mut b = 0;
    while b < BUCKETS - 1 && value >= edges[b] {
        b += 1;
    }
    s.n += 1;
    s.sum += value;
    s.sq += value * value;
    if value > s.max {
        s.max = value;
    }
    s.bucket[b] += 1;
}
