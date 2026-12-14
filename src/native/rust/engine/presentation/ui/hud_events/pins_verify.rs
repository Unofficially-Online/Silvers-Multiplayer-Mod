//! The pins of X4's raise path and of its mission events, checked once each.
use x4::data::{event, mission_objective_hint_update_event};
use x4::image;

use super::c_api;
use super::state::STATE;

/// X4's raise, its event queue, the UI's frame and the named fire as studied (C: hudev_pins); once.
pub fn pins() -> bool {
    if !STATE.checked.is_set() {
        STATE.checked.set(true);
        let mut ok = c_api::image_mapped();
        for i in 0..c_api::PINS {
            if !ok {
                break;
            }
            ok = c_api::pin_listed_ok(i) != 0;
        }
        STATE.ok.set(ok);
    }
    STATE.ok.is_set()
}

/// X4's mission info post, its hint post and PostEvent as studied, and the hint event's type in its vtable
/// (C: hudev_mission_pins); once.
pub fn mission_pins() -> bool {
    if !STATE.mission_checked.is_set() {
        STATE.mission_checked.set(true);
        let mut ok = c_api::image_mapped();
        for i in 0..c_api::MISSION_PINS {
            if !ok {
                break;
            }
            ok = c_api::mission_pin_listed_ok(i) != 0;
        }
        if ok {
            let vtable = image::address(mission_objective_hint_update_event::global::VTABLE.rva);
            let get_type = image::address(mission_objective_hint_update_event::proposed::rva::GET_TYPE);
            ok = vtable.offset(event::slot::TYPE.offset()).read::<usize>() == Some(get_type.value());
        }
        STATE.mission_ok.set(ok);
    }
    STATE.mission_ok.is_set()
}
