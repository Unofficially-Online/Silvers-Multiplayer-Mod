//! Relative transforms for traffic placement. Keep the three f32 products and sums in X4's order.
use x4::Address;

use super::c_api as c;
use super::{views_apply, x4_needs};

/// X4 expects a 16-byte aligned destination for each transform.
#[repr(align(16))]
struct Transform([f32; 16]);

/// Project one vector onto the three rows of the reference frame.
fn project(vector: &[f32], frame: &[f32; 16], output: &mut [f32]) {
    for (value, axis) in output[..3].iter_mut().zip(frame[4..].chunks_exact(4)) {
        *value = vector[0] * axis[0] + vector[1] * axis[1] + vector[2] * axis[2];
    }
}

/// Return the simulated transform only during this thread's pass in one common cluster.
pub fn relative(a: Address, b: Address) -> Option<[f32; 16]> {
    if a.is_null() || b.is_null() || !views_apply::ours() {
        return None;
    }
    let cluster = x4_needs::cluster(a);
    if cluster.is_null() || x4_needs::cluster(b) != cluster {
        return None;
    }
    c::count_relative();
    let mut first = Transform([0.0; 16]);
    let mut second = Transform([0.0; 16]);
    let now = c::thread_time();
    c::transform(a, &mut first.0, now, cluster);
    c::transform(b, &mut second.0, now, cluster);
    let a = first.0;
    let b = second.0;
    let delta = [a[0] - b[0], a[1] - b[1], a[2] - b[2]];
    let mut result = [0.0; 16];
    project(&delta, &b, &mut result);
    for (axis, out) in a[4..].chunks_exact(4).zip(result[4..].chunks_exact_mut(4)) {
        project(axis, &b, out);
    }
    Some(result)
}
