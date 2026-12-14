//! The own ship's drive as its pathing agent has it: boost, travel, travel starting, highway (C: osolv_drive).
use x4::Address;
use x4::data::{controller, flight_parameters, pathing_manager};

/// Boost, travel, travel starting, highway of the controller's agent: bits 1 2 4 8; 16 unread (C's
/// osolv_drive).
pub fn drive(c: Address) -> u32 {
    if c.is_null() {
        return 16;
    }
    let Some(agent) = c.offset(controller::proposed::AGENT).read::<usize>() else {
        return 16;
    };
    if agent == 0 {
        return 16;
    }
    let Some(index) = x4::image::read_global::<u32>(&pathing_manager::global::STATE_BUFFER_INDEX_WRITE)
    else {
        return 16;
    };
    if index > 1 {
        return 16;
    }
    let bank =
        flight_parameters::proposed::SLOT_SIZE as usize * index as usize + flight_parameters::proposed::FLAGS;
    let Some(b) = Address::new(agent).offset(bank).read::<[u8; 4]>() else {
        return 16;
    };
    u32::from(b[1] != 0)
        | (u32::from(b[2] != 0) << 1)
        | (u32::from(b[3] != 0) << 2)
        | (u32::from(b[0] != 0) << 3)
}
