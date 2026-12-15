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

/// Displacement in the rendered figure's room, in metres.
fn distance(a: &Pose, b: &Pose) -> f64 {
    math::hypot(math::hypot(a.t[0] - b.t[0], a.t[1] - b.t[1]), a.t[2] - b.t[2])
}

/// The view cache can still contain a platform's rest transform. Express the player's live pose
/// in that frame so composing the published node above it puts the figure at the rider's actual height.
fn on_platform(slot: u32, parent: Address, bank: u32) -> Option<Pose> {
    let player = c_api::ride_player(slot);
    let mut now = 0.0;
    if player.is_null() || parent.is_null() || c_api::ride_time(&mut now) == 0 {
        return None;
    }
    let frame = c_api::pointer(c_api::view_cache(parent, bank))?;
    if frame.is_null() || frame == parent || frame == c_api::zone() {
        return None;
    }
    let inverse = c_api::inverse(&in_zone(parent, bank, frame)?)?;
    let mut real = [0.0; 16];
    if c_api::ride_sample(player, now, frame, real.as_mut_ptr()) == 0 {
        return None;
    }
    let mut local = Pose::default();
    c_api::ride_local(&c_api::pose(&real), &inverse, &mut local);
    Some(local)
}

/// Ignore changes within two centimetres and reject a different frame beyond thirty metres.
pub fn ride(slot: u32, parent: Address, bank: u32, mut place: RawPose) -> RawPose {
    let Some(local) = on_platform(slot, parent, bank) else { return place };
    let off = distance(&local, &c_api::pose(&place));
    if off <= 0.02 {
        return place;
    }
    if off > 30.0 {
        c_api::bump_part_far();
        return place;
    }
    c_api::write_pose(&local, &mut place);
    c_api::bump_part_fixed();
    if off > c_api::part_max() {
        c_api::set_part_max(off);
    }
    place
}

/// Compare positions in three dimensions, including a shift on a turned platform.
#[cfg(test)]
mod tests {
    use super::{Pose, distance};

    /// A displacement across a deck and a change of height both count.
    #[test]
    fn platform_displacement() {
        let origin = Pose::default();
        let moved = Pose { t: [0.0, 3.0, -4.0], ..Pose::default() };
        assert_eq!(distance(&origin, &origin), 0.0);
        assert_eq!(distance(&origin, &moved), 5.0);
    }
}
