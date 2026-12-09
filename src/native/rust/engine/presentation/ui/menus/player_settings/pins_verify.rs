//! The pins: every function the readers replace or follow and every setter or getter whose fields the scopes
//! exchange still as studied (C's pin table, which tests replace), and the player's owner slot.
use x4::{data, image};

use super::c_api;
use super::state::STATE;
use super::world_read::load_pointer;

/// Every pinned function and the player's owner slot are as pinned; checked once, the first miss's RVA in
/// pin_failed_rva (pss_pins).
pub fn pins() -> bool {
    if STATE.pins_checked.get() == 0 {
        let mut ok = true;
        let mut i = 0;
        while ok && i < c_api::pin_count() {
            ok = c_api::pin_holds(i) != 0;
            if !ok {
                c_api::set_pin_failed_rva(c_api::pin_rva(i));
            }
            i += 1;
        }
        // The canonical player's vtable slot 706 is the pinned owner function.
        if ok && c_api::pin_count() != 0 {
            let vtable = image::address(data::player::global::VTABLE.rva);
            let owner = load_pointer(vtable.offset(data::entity::slot::GET_OWNER.offset()));
            ok = owner == image::address(data::entity::proposed::rva::GET_OWNER);
            if !ok {
                c_api::set_pin_failed_rva(data::player::global::VTABLE.rva);
            }
        }
        STATE.pins_checked.set(if ok { 1 } else { -1 });
    }
    STATE.pins_checked.get() == 1
}
