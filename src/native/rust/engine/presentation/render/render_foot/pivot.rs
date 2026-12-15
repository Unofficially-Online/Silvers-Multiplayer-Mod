//! Render another player's view heading at the player's own position, between two known simulation poses.
use x4::math;

use super::types::{BACK, CARRY, CYCLE, FOLLOW, Item, Pose};
use super::{c_api, rooms_compute};

/// A live session can confirm an active pivot but cannot switch one on.
pub fn arm(on: bool, started: bool) -> bool {
    if !on {
        return false;
    }
    if started {
        return c_api::pivot_on() != 0;
    }
    if c_api::armed() == 0 || !matches!(c_api::mode(), FOLLOW | CARRY | CYCLE) {
        return false;
    }
    c_api::set_pivot(1);
    c_api::set_pivot_frames(0);
    c_api::set_pivot_held(0);
    c_api::set_pivot_max(0.0);
    true
}

/// Keep time between the previous sample and the latest one. NaN uses the previous sample.
fn bounded(t: f64) -> (f64, bool) {
    if t.is_nan() || t < -1.0 {
        (-1.0, true)
    } else if t > 0.0 {
        (0.0, true)
    } else {
        (t, false)
    }
}

/// Draw one step behind the scene clock with the walking eye offset.
pub fn time(scene: f64, shift: f64) -> (f64, bool) {
    bounded(scene + shift - 1.0)
}

/// Sample even a rendering-only frame. The release counts held times only when pivoting.
pub fn sample() {
    let scene = if c_api::display_window() != 0 { c_api::display_time() } else { 0.0 };
    let shift = if c_api::display_window() != 0 { c_api::eye_shift() } else { 0.0 };
    let (t, held) = time(scene, shift);
    c_api::set_pivot_time(t);
    if held && c_api::pivot_on() != 0 {
        c_api::set_pivot_held(c_api::pivot_held().wrapping_add(1));
    }
}

/// Rotate all axes about the parent's up direction, preserving position, scale and tilt.
pub fn face(d: &mut Pose, heading: f64) -> f64 {
    let (fx, fz) = (d.r[6], d.r[8]);
    let radius = math::hypot(fx, fz);
    if radius.is_nan() || radius <= 1e-6 || !heading.is_finite() {
        return 0.0;
    }
    let angle = rooms_compute::wrap(heading - math::atan2(fx, fz));
    let c = math::cos(angle);
    let sn = math::sin(angle);
    for axis in d.r.chunks_exact_mut(3) {
        let (x, z) = (axis[0], axis[2]);
        axis[0] = x * c + z * sn;
        axis[2] = -x * sn + z * c;
    }
    angle.abs()
}

/// Sample horizontal position and heading together. A first placement has no motion to interpolate.
pub fn place(item: &Item, at: f64, enabled: bool, d: &mut Pose) -> (f64, f64) {
    let raw = if item.place_motion.get() != 0 { at } else { 0.0 };
    let t = if enabled { bounded(raw).0 } else { raw };
    let heading = item.place.at(2) + t * item.place_d.at(2);
    let back = if enabled { 0.0 } else { BACK };
    d.t[0] = item.place.at(0) + t * item.place_d.at(0) - back * math::sin(heading);
    d.t[2] = item.place.at(1) + t * item.place_d.at(1) - back * math::cos(heading);
    let turn = if enabled { face(d, heading) } else { 0.0 };
    (t, turn)
}

#[cfg(test)]
/// Time and position regressions independent of the live render clock.
mod tests {
    use super::*;

    /// The eye adjustment can hit either boundary. Neither a wall nor a missing sample allows extrapolation.
    #[test]
    fn never_walk_past_the_last_step() {
        assert_eq!(time(0.0, 0.0), (-1.0, false));
        assert_eq!(time(0.5, 0.25), (-0.25, false));
        assert_eq!(time(0.75, 0.5), (0.0, true));
        assert_eq!(time(-0.5, 0.0), (-1.0, true));
        assert_eq!(time(f64::NAN, 0.0), (-1.0, true));
    }

    /// A facing change far from the room origin must leave all coordinates untouched.
    #[test]
    fn in_place_turn_keeps_position() {
        let mut pose = Pose { r: [1.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 1.0], t: [120.0, 1.25, -340.0] };
        let before = pose.t;
        let angle = core::f64::consts::FRAC_PI_2;
        assert!((face(&mut pose, angle) - angle).abs() < 1e-12);
        assert_eq!(pose.t, before);
        assert!((pose.r[6] - 1.0).abs() < 1e-12);
        assert!(pose.r[8].abs() < 1e-12);
    }
}
