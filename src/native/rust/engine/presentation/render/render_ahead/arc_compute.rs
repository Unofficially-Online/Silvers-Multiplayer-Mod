//! Sum a constant body turn and displacement over a possibly fractional number of steps.
use x4::math::{cos, sin};

use super::c_api;
use super::types::{Matrix, Pose, Vector};

/// The perpendicular component of the motion around an axis.
fn cross(a: Vector, b: Vector) -> Vector {
    [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]]
}

/// Project a parent-frame displacement onto each of the ship's local axes.
pub fn local(motion: &Vector, axes: &Matrix) -> Vector {
    core::array::from_fn(|i| c_api::dot_row(motion, axes, i))
}

/// Express a local displacement in the parent frame.
pub fn parent(motion: Vector, axes: &Matrix) -> Vector {
    core::array::from_fn(|i| motion[0] * axes[i] + motion[1] * axes[3 + i] + motion[2] * axes[6 + i])
}

/// Return total travel and the displacement of a single step at the end of the arc.
fn travel(motion: Vector, turn: Vector, angle: f64, steps: f64) -> (Vector, Vector) {
    let mut axis = [0.0; 3];
    let mut along = 0.0;
    let mut side = [0.0; 3];
    let (mut forward_sum, mut side_sum) = (steps, 0.0);
    let (mut cosine, mut sine) = (1.0, 0.0);
    if angle > 1e-6 {
        let half = 0.5 * angle;
        let divisor = 2.0 * sin(half);
        axis = turn.map(|w| w / angle);
        along = c_api::dot(&axis, &motion);
        side = cross(axis, motion);
        forward_sum = (sin((steps + 0.5) * angle) - sin(half)) / divisor;
        side_sum = (cos(half) - cos((steps + 0.5) * angle)) / divisor;
        cosine = cos(steps * angle);
        sine = sin(steps * angle);
    }
    let mut total = [0.0; 3];
    let mut last = [0.0; 3];
    for i in 0..3 {
        let parallel = axis[i] * along;
        total[i] = parallel * steps + (motion[i] - parallel) * forward_sum + side[i] * side_sum;
        last[i] = parallel + (motion[i] - parallel) * cosine + side[i] * sine;
    }
    (total, last)
}

/// Advance the pose and return the new step vector, retaining the order of the translation additions.
pub fn advance(start: Pose, step: Vector, turn: Vector, steps: f64) -> (Pose, Vector) {
    let angle = c_api::norm(&turn);
    let motion = local(&step, &start.r);
    let (total, last) = travel(motion, turn, angle, steps);
    let rotation = c_api::rotation(&turn.map(|w| steps * w));
    let r = c_api::multiply(&rotation, &start.r);
    let t = core::array::from_fn(|i| {
        start.t[i] + total[0] * start.r[i] + total[1] * start.r[3 + i] + total[2] * start.r[6 + i]
    });
    (Pose { r, t }, parent(last, &start.r))
}
