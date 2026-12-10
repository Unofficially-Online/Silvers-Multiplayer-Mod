//! Poses: the floats of a pose block, whether a block is the sampled one, a pose along a path of poses, and the
//! error statistics' sums.
use core::ffi::c_uint;

use x4::float::to_u32_c;
use x4::math;

use super::c_api;
use super::slot::{Pose, Stat};
use super::types::{ALONG_SAME, AXES, BUCKETS, SAME_POSITION, SAME_ROTATION};

/// The pose block's twelve floats of `pose` (C's opred_floats).
pub fn floats(pose: &Pose, out: &mut [f32; 12]) {
    c_api::floats_of(pose, out);
}

/// Whether the pose block holds `xyz` (C's opred_same): slot 10 finds the sampled block.
pub fn same(block: &[f32; 16], xyz: &[f32; 12]) -> bool {
    let mut deviation = [0.0; 2];
    c_api::view_deviation(block, xyz, &mut deviation);
    deviation[0] <= SAME_POSITION && deviation[1] <= SAME_ROTATION
}

/// The pose `steps` (fractional) along `path` from `base`, and the rates there; past its end the last step's go
/// on (C's opred_along).
pub fn along(base: &Pose, path: &[Pose], steps: f64, out: &mut Pose, rates: &mut [f64; AXES]) {
    let count = path.len() as c_uint;
    let mut k: c_uint = if steps > 0.0 { to_u32_c(math::ceil(steps - ALONG_SAME)) } else { 1 };
    if k < 1 {
        k = 1;
    }
    if k > count {
        k = count;
    }
    let from = if k > 1 { path[(k - 2) as usize] } else { *base };
    let last = path[(k - 1) as usize];
    c_api::rates_between(&from, &last, c_api::tick_dt(), rates);
    let part = steps - f64::from(k - 1);
    *out = if math::fabs(part - 1.0) < ALONG_SAME { last } else { from };
    if math::fabs(part - 1.0) >= ALONG_SAME && part > 0.0 {
        c_api::advance(out, rates, part * c_api::tick_dt());
    }
}

/// Adds `value` to a statistic (C's opred_stat_add; non-finite values are left out), bucketed by `edges`.
pub fn stat_add(s: &mut Stat, value: f64, edges: Option<&[f64; BUCKETS - 1]>) {
    if !value.is_finite() {
        return;
    }
    let mut b = 0;
    if let Some(edges) = edges {
        while b < BUCKETS - 1 && value >= edges[b] {
            b += 1;
        }
    }
    s.n += 1;
    s.sum += value;
    s.sq += value * value;
    if value > s.max {
        s.max = value;
    }
    s.bucket[b] += 1;
}
