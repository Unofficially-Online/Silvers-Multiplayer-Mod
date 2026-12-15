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
/// Distance outside the half sizes on each axis, in the same order as the trigger test.
fn delta(place: &[f32; 3], b: &[f32; BOX_FLOATS]) -> [f32; 3] {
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
    d
}

/// True when the place stands in the trigger's cylinder (pfdoor_in_cylinder).
pub fn in_cylinder(place: &[f32; 3], b: &[f32; BOX_FLOATS]) -> bool {
    let d = delta(place, b);
    d[0] * d[0] + d[2] * d[2] < b[RADIUS] * b[RADIUS] + TOLERANCE
        && x4::math::fabsf(d[1]) < b[HEIGHT] + TOLERANCE
}

/// Signed distance beyond the horizontal or vertical limit, whichever is greater.
pub fn excess(place: &[f32; 3], b: &[f32; BOX_FLOATS]) -> f32 {
    let d = delta(place, b);
    let across = x4::math::sqrtf(d[0] * d[0] + d[2] * d[2]) - b[RADIUS];
    let up = x4::math::fabsf(d[1]) - b[HEIGHT];
    if across > up { across } else { up }
}

/// Retain the first trigger in a new window, then only strictly closer triggers.
pub fn replace(valid: bool, previous: u64, window: u64, best: f32, distance: f32) -> bool {
    !valid || previous != window || distance < best
}

#[cfg(test)]
mod tests {
    use super::{excess, replace};

    /// A door in another room still has a measurable distance, even if it cannot open.
    #[test]
    fn distance_and_window_selection() {
        let b = [1.0, 2.0, 0.5, 0.0, 10.0, 0.0, -3.0, 0.0, 0.0, 0.0, 0.0, 0.0, 1.5, 0.25];
        assert!(excess(&[10.5, 1.0, -3.2], &b) <= 0.0);
        assert_eq!(excess(&[13.5, 0.0, -3.0], &b), 1.0);
        assert_eq!(excess(&[10.0, 3.25, -3.0], &b), 1.0);
        assert!(replace(false, 20, 20, 0.0, 0.4));
        assert!(!replace(true, 20, 20, 0.4, 3.0));
        assert!(!replace(true, 20, 20, 0.4, 0.4));
        assert!(replace(true, 20, 20, 0.4, 0.3));
        assert!(replace(true, 20, 21, 0.4, 3.0));
    }
}
