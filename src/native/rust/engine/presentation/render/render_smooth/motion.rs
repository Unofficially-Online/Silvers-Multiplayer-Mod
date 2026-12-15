//! Keep the order of the display layer's double-precision motion calculations.
use super::c_api as c;
use super::types::{MOVE_M, MOVE_RAD, Pose, SNAP_ANGLE, SNAP_POSITION, Vector};

/// Compare the representation, including padding lanes and the sign of zero.
pub fn same_bits(a: &[f32], b: &[f32]) -> bool {
    a.iter().zip(b).all(|(x, y)| x.to_bits() == y.to_bits())
}

/// Translate a point from the parent frame to the sector.
pub fn sector(point: Vector, parent: &Pose) -> Vector {
    let r = &parent.r;
    core::array::from_fn(|j| point[0] * r[j] + point[1] * r[3 + j] + point[2] * r[6 + j] + parent.t[j])
}

/// Preserve the sum of squares in axis order.
pub fn distance2(a: Vector, b: Vector) -> f64 {
    let mut result = 0.0;
    for (x, y) in a.into_iter().zip(b) {
        let delta = x - y;
        result += delta * delta;
    }
    result
}

/// One step's displacement and rotation with their common teleport guard.
pub struct Step {
    /// Displacement in parent coordinates.
    pub dp: Vector,
    /// Displacement length.
    pub metres: f64,
    /// Magnitude of rotation.
    pub radians: f64,
    /// Measurable translation.
    pub moving: bool,
    /// Measurable turn.
    pub turning: bool,
}

/// Snap limits are inclusive and movement thresholds are strict.
pub fn step(previous: &Pose, now: &Pose) -> Step {
    let mut dp = [0.0; 3];
    let mut turn = [0.0; 3];
    c::motion(previous, now, dp.as_mut_ptr(), turn.as_mut_ptr());
    let metres = c::norm(dp.as_ptr());
    let radians = c::norm(turn.as_ptr());
    let smooth = metres <= SNAP_POSITION && radians <= SNAP_ANGLE;
    Step { dp, metres, radians, moving: smooth && metres > MOVE_M, turning: smooth && radians > MOVE_RAD }
}
