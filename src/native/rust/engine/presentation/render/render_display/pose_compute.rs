//! Row-vector transforms, step motion and error measurements, all in double precision.
use x4::math;

use super::c_api as c;
use super::types::{Matrix, Pose, RawPose, Stat, Vector};

/// Transform that leaves every point in place.
pub const IDENTITY: Pose = Pose { r: [1.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 1.0], t: [0.0; 3] };

/// The fourth component of each row is opaque to the pose code.
pub fn finite(rows: &RawPose) -> bool {
    rows.chunks_exact(4).all(|row| row[..3].iter().all(|v| v.is_finite()))
}

/// The translation occupies the first row, then come the three rotation rows.
pub fn decode(rows: &RawPose) -> Pose {
    Pose {
        t: core::array::from_fn(|i| f64::from(rows[i])),
        r: core::array::from_fn(|i| f64::from(rows[4 * (1 + i / 3) + i % 3])),
    }
}

/// Replace only the three active columns in the destination.
pub fn encode(pose: Pose, rows: &mut [f32]) {
    for (i, t) in pose.t.into_iter().enumerate() {
        rows[i] = t as f32;
        for j in 0..3 {
            rows[4 * (i + 1) + j] = pose.r[3 * i + j] as f32;
        }
    }
}

/// Project a row vector onto one column in multiplication order.
fn project(v: Vector, r: &Matrix, j: usize) -> f64 {
    v[0] * r[j] + v[1] * r[3 + j] + v[2] * r[6 + j]
}

/// Apply the first transform in the second transform's frame.
pub fn compose(a: Pose, b: Pose) -> Pose {
    Pose { r: c::multiply(&a.r, &b.r), t: core::array::from_fn(|j| project(a.t, &b.r, j) + b.t[j]) }
}

/// Invert the full matrix, declining singular and unordered determinants.
pub fn inverse(pose: Pose) -> Option<Pose> {
    let m = pose.r;
    let adj = [
        m[4] * m[8] - m[5] * m[7],
        m[2] * m[7] - m[1] * m[8],
        m[1] * m[5] - m[2] * m[4],
        m[5] * m[6] - m[3] * m[8],
        m[0] * m[8] - m[2] * m[6],
        m[2] * m[3] - m[0] * m[5],
        m[3] * m[7] - m[4] * m[6],
        m[1] * m[6] - m[0] * m[7],
        m[0] * m[4] - m[1] * m[3],
    ];
    let det = m[0] * adj[0] + m[1] * adj[3] + m[2] * adj[6];
    if det.is_nan() || math::fabs(det) <= 1e-12 {
        return None;
    }
    let r = adj.map(|v| v / det);
    Some(Pose { r, t: core::array::from_fn(|j| -project(pose.t, &r, j)) })
}

/// Measure a step in metres and in the local rotation frame.
pub fn motion(a: Pose, b: Pose) -> (Vector, Vector) {
    let dp = core::array::from_fn(|i| b.t[i] - a.t[i]);
    (dp, c::local_turn(&b.r, &a.r))
}

/// Continue the last displacement by a signed fraction of a step.
pub fn advance(pose: Pose, dp: Vector, turn: Vector, steps: f64) -> Pose {
    let rotation = c::rotation(turn.map(|w| steps * w));
    Pose { r: c::multiply(&rotation, &pose.r), t: core::array::from_fn(|i| pose.t[i] + steps * dp[i]) }
}

/// Length of a three-dimensional displacement.
pub fn norm(v: Vector) -> f64 {
    math::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2])
}

/// Check rotation first, preserving the one-sided rejection test on each element.
pub fn is_identity(pose: Pose) -> bool {
    if pose.r.iter().zip(IDENTITY.r).any(|(x, id)| math::fabs(*x - id) > 1e-9) {
        return false;
    }
    norm(pose.t) <= 1e-6
}

/// Accumulate a non-negative measurement and optionally classify it by upper bounds.
pub fn add(stat: &Stat, value: f64, edges: Option<&[f64]>) {
    let v = if value >= 0.0 { value } else { 1e30 };
    stat.n.bump();
    stat.sum.set(stat.sum.get() + v);
    if v > stat.max.get() {
        stat.max.set(v);
    }
    if let Some(edges) = edges {
        let index = edges.iter().take_while(|&&edge| v >= edge).count();
        stat.bucket.bump_at(index);
    }
}

/// Compare the constant-motion prediction to the next simulated pose.
pub fn error(prev: Pose, dp: Vector, turn: Vector, now: Pose, metres: &Stat, radians: &Stat) {
    let guess = advance(prev, dp, turn, 1.0);
    let delta = core::array::from_fn(|i| now.t[i] - guess.t[i]);
    add(metres, norm(delta), Some(c::edges()));
    add(radians, c::angle(&now.r, &guess.r), None);
}

/// Distinguish a placement from the motion to be drawn on this step.
pub fn snapped(dp: Vector, w: Vector, metres: f64) -> bool {
    norm(dp) > metres || norm(w) > super::types::SNAP_ANGLE
}

/// Map a point to a sector coordinate without computing an unused rotation matrix.
pub fn coordinate(zone: Pose, point: Vector, j: usize) -> f64 {
    project(point, &zone.r, j) + zone.t[j]
}
