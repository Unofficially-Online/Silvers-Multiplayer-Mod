//! Infer the centre of rotation and compute the correction relative to the bank as it stands now.
use x4::Address;

use super::models_resolve::Model;
use super::types::{Bank, HUNG, Matrix, Pose, ROTATE, TURN_MAX, Vector};
use super::{c_api, frames_compute as frames, x4_needs};

/// The centre implied by the model, checked against the holomap only for a zone frame.
fn centre(model: &Model, offset: &Pose, map: Address) -> Vector {
    let t = offset.t;
    let r = model.from;
    let centre: Vector =
        core::array::from_fn(|j| model.pose.t[j] - (t[0] * r[j] + t[1] * r[3 + j] + t[2] * r[6 + j]));
    if model.kind != HUNG
        && let Some(actual) = c_api::sample_centre(map.offset(x4_needs::CENTRE))
        && actual[0].is_finite()
        && actual[1].is_finite()
        && actual[2].is_finite()
    {
        let delta = core::array::from_fn(|i| centre[i] - f64::from(actual[i]));
        let error = c_api::norm(&delta);
        if error > c_api::centre_err_max() {
            c_api::set_centre_err_max(error);
        }
    }
    centre
}

/// Observe valid turns before checking the tiny-angle threshold and the write mode.
fn allowed(turn: f64) -> bool {
    if turn > TURN_MAX {
        c_api::bump_big();
        if turn > c_api::big_max() {
            c_api::set_big_max(turn);
        }
        return false;
    }
    c_api::add_turn(turn);
    c_api::set_d_last(turn);
    if turn > c_api::d_max() {
        c_api::set_d_max(turn);
    }
    if turn > 1e-9 {
        return c_api::mode() == ROTATE;
    }
    c_api::bump_identity();
    false
}

/// Apply the frame change to the original entry about its centre.
fn rotated(start: &Pose, delta: &Matrix, centre: Vector) -> Pose {
    let r = c_api::multiply(&start.r, delta);
    let t = core::array::from_fn(|j| {
        (start.t[0] - centre[0]) * delta[j]
            + (start.t[1] - centre[1]) * delta[3 + j]
            + (start.t[2] - centre[2]) * delta[6 + j]
            + centre[j]
    });
    Pose { r, t }
}

/// A previous display pass may already have changed the current camera pose.
pub fn change(model: &Model, offset: &Pose, map: Address, bytes: &Bank) -> Option<Pose> {
    let centre = centre(model, offset, map);
    let delta = frames::relative(&model.from, &model.to);
    if !allowed(frames::angle(&model.from, &model.to)) {
        return None;
    }
    let next = rotated(&model.pose, &delta, centre);
    let now = c_api::pose(&c_api::entry(bytes, model.index));
    let Some(inverse) = c_api::inverse(&now) else {
        c_api::bump_table();
        return None;
    };
    Some(c_api::compose(&next, &inverse))
}
