//! A walking guest stays in the moving ship's room until the ride ends or the guest steps off.
use x4::Address;

use super::c_api;

/// A moving entry may have no animation times yet. Allow eight seconds in that case.
pub fn duration(seconds: f64) -> f64 {
    if seconds > 0.0 && seconds < 60.0 { seconds } else { 8.0 }
}

/// The presser and any player standing on this ship in the preceding second get a ride.
fn rides(pressed: bool, ship: u64, floor: u64, since: f64) -> bool {
    pressed || (ship != 0 && ship == floor && (0.0..=1.0).contains(&since))
}

/// Read the most recent floor at the time the action is replayed.
pub fn rider(k: u32, ship: u64, now: f64, presser: u32) -> bool {
    rides(k == presser, ship, c_api::lift_ground(k), now - c_api::lift_sample(k))
}

/// Horizontal movement relative to the ship. A change in height alone never cancels the ride.
fn aboard((x, z): (f32, f32), (start_x, start_z): (f32, f32)) -> bool {
    let dx = x - start_x;
    let dz = z - start_z;
    dx * dx + dz * dz <= 1.0
}

/// Hold only changes out of this room, including the final instant of the ride.
pub fn hold(k: u32, old: Address, room: Address, now: f64, place: Option<(f32, f32)>) -> bool {
    let target = c_api::lift_room(k);
    if target.is_null() {
        return false;
    }
    let until = c_api::lift_until(k);
    if now > until || now.is_nan() || until.is_nan() {
        c_api::lift_clear(k, 0);
        return false;
    }
    if let Some((x, z)) = place {
        if c_api::lift_anchored(k) == 0 {
            c_api::lift_anchor(k, x, z);
        } else if !aboard((x, z), (c_api::lift_x(k), c_api::lift_z(k))) {
            c_api::lift_clear(k, 1);
            return false;
        }
    }
    if old != target || room == target {
        return false;
    }
    c_api::lift_hold_add();
    true
}

/// The press and controller must agree about time and horizontal distance.
#[cfg(test)]
mod tests {
    use super::*;

    /// Include the presser and the last second of floor samples, excluding later or foreign samples.
    #[test]
    fn riders() {
        assert!(rides(true, 9, 0, 2.0));
        assert!(rides(false, 9, 9, 1.0));
        assert!(!rides(false, 9, 9, 1.01));
        assert!(!rides(false, 9, 9, -0.1));
        assert!(!rides(false, 9, 8, 0.0));
        assert!(!rides(false, 0, 0, 0.0));
    }

    /// Return trips start at a fresh anchor. Unavailable or invalid animation times use the fallback.
    #[test]
    fn returning() {
        assert!(aboard((1.0, 0.0), (0.0, 0.0)));
        assert!(!aboard((1.0, 0.1), (0.0, 0.0)));
        assert!(aboard((1.0, 0.1), (1.0, 0.0)));
        assert_eq!(duration(6.4), 6.4);
        for seconds in [-1.0, 0.0, 60.0, f64::NAN] {
            assert_eq!(duration(seconds), 8.0);
        }
    }
}
