//! Reacquire each walking controller for the place and ground samples separately.
use x4::{Address, image};

use super::types::{RawPose, SLOTS};
use super::{c_api, control_arm, x4_needs};

/// The primary player owns a movement controller. The slots module supplies the other players.
fn controller(slot: u32) -> Option<Address> {
    if slot != 1 {
        let fpc = c_api::walking(slot);
        return (!fpc.is_null()).then_some(fpc);
    }
    if c_api::primary().is_null() {
        return None;
    }
    let fpc = c_api::non_null(c_api::primary().offset(x4_needs::MOVEMENT))?;
    (c_api::pointer(fpc)? == image::address(x4_needs::FPC_VTABLE)).then_some(fpc)
}

/// The player's own pose in the original room.
pub fn place(slot: u32) -> Option<RawPose> {
    let fpc = controller(slot)?;
    c_api::sample_pose(fpc.offset(x4_needs::POSE)).filter(c_api::finite)
}

/// Ground and vertical speed are both required for a known result.
pub fn ground(slot: u32) -> Option<(i8, f32)> {
    let fpc = controller(slot)?;
    let flag = c_api::byte(fpc.offset(x4_needs::GROUND))?;
    if flag > 1 {
        return None;
    }
    let speed = c_api::real(fpc.offset(x4_needs::SPEED))?;
    speed.is_finite().then_some((flag as i8, speed))
}

/// Read the primary player's actual parent or the slot module's upward pointer.
pub fn room(slot: u32) -> Address {
    if slot == 1 {
        if c_api::primary().is_null() {
            return Address::NULL;
        }
        return c_api::pointer(c_api::primary().offset(x4_needs::PARENT)).unwrap_or(Address::NULL);
    }
    if slot <= SLOTS { c_api::room(slot) } else { Address::NULL }
}

/// Recognise an air-to-ground transition only across consecutive walking samples.
pub fn landing() -> bool {
    let flag = if c_api::armed() != 0 {
        ground(control_arm::own()).map_or(-1, |(flag, _)| i32::from(flag))
    } else {
        -1
    };
    let landed =
        flag == 1 && c_api::own_ground() == 0 && c_api::ground_tick().wrapping_add(1) == c_api::issued();
    c_api::set_own_ground(flag);
    c_api::set_ground_tick(c_api::issued());
    if landed {
        c_api::bump_landings();
    }
    landed
}

/// Foot prediction sees the last sample, including the unknown state.
pub fn air() -> i32 {
    if c_api::own_ground() == 0 {
        1
    } else if c_api::own_ground() == 1 {
        0
    } else {
        -1
    }
}
