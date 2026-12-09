//! The camera's head links, walked with X4's own vtable calls: the head made for a controller and the first head.
use core::ffi::c_int;

use x4::Address;
use x4::data::{camera, camera_controller, cockpit_head_camera_movement_controller as head};

use super::types::{IsOfClass, LINKS, NextLink};

/// The heads found on a camera's chain: `mine` the one made for the asked controller, `first` the first one.
#[derive(Clone, Copy)]
pub struct Heads {
    /// The head made for the asked controller, None when none (or none asked).
    pub mine: Option<Address>,
    /// The first head on the chain, None when none.
    pub first: Option<Address>,
}

/// X4's function in the link's vtable at `slot` (C's plain `vt[slot]`, called unchecked: a NULL entry faults).
fn vtable_entry<F: x4::facts::CFn>(vtable: Address, slot: x4::facts::Slot, name: &str) -> F {
    vtable.offset(slot.offset()).load_plain::<Address>().as_c_fn::<F>().expect(name)
}

/// The camera's heads: the one whose owner is `controller` (None: none asked) and the first one (hown_heads).
/// The walk stops at the asked head, at a NULL link or after LINKS links.
pub fn heads(camera_at: Address, controller: Option<Address>) -> Heads {
    let mut found = Heads { mine: None, first: None };
    let Some(mut link) = camera_at.offset(camera::MOVEMENT_CONTROLLER).read::<Address>() else {
        return found;
    };
    let class = c_int::try_from(camera_controller::proposed::CLASS_COCKPIT_HEAD).expect("HOWN_HEAD_CLASS");
    let mut n = 0;
    while !link.is_null() && n < LINKS {
        // C's `*(void *const *const *)link`: the link's vtable, a plain read.
        let vtable = link.load_plain::<Address>();
        let is_of_class: IsOfClass =
            vtable_entry(vtable, camera_controller::proposed::slot::IS_OF_CLASS, "HOWN_ISA_SLOT");
        if is_of_class(link, class) != 0 {
            if found.first.is_none() {
                found.first = Some(link);
            }
            if let Some(controller) = controller
                && link.offset(head::PLAYER_CONTROLLER).read::<Address>() == Some(controller)
            {
                found.mine = Some(link);
                return found;
            }
        }
        let next: NextLink = vtable_entry(vtable, camera_controller::proposed::slot::NEXT, "HOWN_NEXT_SLOT");
        link = next(link);
        n += 1;
    }
    found
}
