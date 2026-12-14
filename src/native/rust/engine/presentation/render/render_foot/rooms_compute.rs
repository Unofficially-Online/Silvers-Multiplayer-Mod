//! Compose the published poses from one room to another through the camera zone.
use core::f64::consts::PI;

use x4::{Address, math};

use super::types::{CHAIN, Pose, RawPose};
use super::{c_api, x4_needs};

/// Round the forward axis heading to float before the step sample promotes it.
pub fn yaw(pose: &RawPose) -> f32 {
    math::atan2(f64::from(pose[12]), f64::from(pose[14])) as f32
}

/// Preserve both signed endpoints of the heading interval.
pub fn wrap(mut angle: f64) -> f64 {
    while angle > PI {
        angle -= 2.0 * PI;
    }
    while angle < -PI {
        angle += 2.0 * PI;
    }
    angle
}

/// Compose each nonempty published block and require that the walk ended in the requested zone.
pub fn in_zone(mut at: Address, bank: u32, zone: Address) -> Option<Pose> {
    let mut frame = c_api::identity();
    for _ in 0..CHAIN {
        if at.is_null() || at == zone {
            break;
        }
        let view = c_api::view_cache(at, bank);
        let parent = c_api::pointer(view)?;
        let block = c_api::pointer(view.offset(x4_needs::BLOCK))?;
        if !block.is_null() {
            let pose = c_api::sample_pose(block).filter(c_api::finite)?;
            frame = c_api::compose(&frame, &c_api::pose(&pose));
        }
        at = parent;
    }
    (at == zone).then_some(frame)
}

/// Re-express the walking pose in the figure's room, preserving the fourth lane of each row.
pub fn across(from: Address, to: Address, bank: u32, place: &RawPose) -> Option<RawPose> {
    if from.is_null() || to.is_null() || c_api::zone().is_null() {
        return None;
    }
    let source = in_zone(from, bank, c_api::zone())?;
    let destination = in_zone(to, bank, c_api::zone())?;
    let inverse = c_api::inverse(&destination)?;
    let in_world = c_api::compose(&c_api::pose(place), &source);
    let in_room = c_api::compose(&in_world, &inverse);
    let mut result = *place;
    c_api::write_pose(&in_room, &mut result);
    c_api::finite(&result).then_some(result)
}
