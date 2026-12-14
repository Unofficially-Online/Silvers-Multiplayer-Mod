//! Evaluate a predicted pose at the frame offset and give shots their endpoint displacement.
use x4::Address;
use x4::math::exp;

use super::c_api;
use super::types::{Pose, SHIPS, Ship, TAU, Vector};

/// Fraction of the last correction still visible after the given number of steps.
pub fn left(steps: f64) -> f64 {
    exp(-steps * c_api::tick_dt() / TAU)
}

/// Extrapolate the predicted pose and apply the remaining translation and local turn.
pub fn pose(ship: &Ship, steps: f64) -> Pose {
    let keep = left(steps);
    let mut pose = c_api::frame_pose(ship, steps);
    let mut turn = [0.0; 3];
    for (i, correction) in turn.iter_mut().enumerate() {
        pose.t[i] += keep * ship.cp.at(i);
        *correction = keep * ship.cr.at(i);
    }
    c_api::rotate_in_place(&c_api::rotation(&turn), &mut pose.r);
    pose
}

/// A valid one-based place always points into the same C table as render_shots.
fn entry(place: u32) -> Option<&'static Ship> {
    let i = place.checked_sub(1)? as usize;
    (i < SHIPS).then(|| c_api::ship(i))
}

/// Only a prediction from this step can replace the regular display pose.
pub fn shown(place: u32, steps: f64) -> Option<Pose> {
    let ship = entry(place)?;
    (ship.id.get() != 0 && ship.tick.get() == c_api::issued()).then(|| pose(ship, steps))
}

/// The difference between the corrected prediction and the extrapolated simulation.
pub fn lead(ship: &Ship, steps: f64, keep: f64) -> Vector {
    core::array::from_fn(|i| {
        ship.g.get().t[i] + steps * ship.dp.at(i) + keep * ship.cp.at(i)
            - (ship.at.at(i) + steps * ship.step.at(i))
    })
}

/// Shots require a matching nonzero ID, the current tick and a positive lead.
pub fn at(place: u32, id: u64) -> Option<&'static Ship> {
    let ship = entry(place)?;
    (ship.id.get() == id && id != 0 && ship.tick.get() == c_api::issued() && ship.h.get() > 0.0)
        .then_some(ship)
}

/// Manual aim may also use the previous tick's lead before this step has been sampled.
pub fn steps_of(object: Address) -> f64 {
    if c_api::armed() != 0 && c_api::ramp() > 0.0 && !object.is_null() {
        for ship in (0..SHIPS).map(c_api::ship) {
            if ship.id.get() != 0
                && ship.object.get() == object
                && ship.tick.get().wrapping_add(1) >= c_api::issued()
            {
                return ship.h.get();
            }
        }
    }
    0.0
}
