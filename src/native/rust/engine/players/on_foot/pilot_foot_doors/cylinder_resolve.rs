//! X4's cylinder round a trigger: the place's distance outside the box's half sizes on each axis, then within the
//! radius across and the height up and down. Floats in C's order and types (the answer opens doors in the simulation).
use super::types::BOX_FLOATS;

/// The tolerance X4 adds to the squared radius and to the height.
const TOLERANCE: f32 = 0.0001;
/// Where the box's centre starts in its floats.
const CENTRE: usize = 4;
/// The box's radius across.
const RADIUS: usize = 12;
/// The box's height up and down.
const HEIGHT: usize = 13;

// `b[i] + x` keeps C's operand order (which NaN wins), so not `x += b[i]`.
#[allow(clippy::assign_op_pattern)]
/// True when the place stands in the trigger's cylinder (pfdoor_in_cylinder).
pub fn in_cylinder(place: &[f32; 3], b: &[f32; BOX_FLOATS]) -> bool {
    let mut d = [0f32; 3];
    for (i, out) in d.iter_mut().enumerate() {
        let mut x = place[i] - b[CENTRE + i];
        if x <= 0.0 {
            x = b[i] + x;
            if x >= 0.0 {
                x = 0.0;
            }
        } else {
            x -= b[i];
            if x <= 0.0 {
                x = 0.0;
            }
        }
        *out = x;
    }
    d[0] * d[0] + d[2] * d[2] < b[RADIUS] * b[RADIUS] + TOLERANCE
        && x4::math::fabsf(d[1]) < b[HEIGHT] + TOLERANCE
}
