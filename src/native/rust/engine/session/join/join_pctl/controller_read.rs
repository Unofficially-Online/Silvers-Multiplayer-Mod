//! The controller and the ship it steers (C's jpctl_own).
use x4::Address;
use x4::data::{component, player_controller};

use super::c_api::find_controller;

/// The controller and the runtime ID of the ship it controls; None without both (every read guarded, as C's).
pub fn read_controller() -> Option<(Address, u64)> {
    let controller = find_controller();
    if controller.is_null() {
        return None;
    }
    let ship = controller.offset(player_controller::proposed::CONTROLLED.offset).read::<Address>()?;
    if ship.is_null() {
        return None;
    }
    let runtime = ship.offset(component::RUNTIME_ID.offset).read::<u64>()?;
    (runtime != 0).then_some((controller, runtime))
}
