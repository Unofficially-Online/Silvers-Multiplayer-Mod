//! The X4 code the slots rely on, checked before arming (pilot_native's arming, UI thread, before the first
//! tick), and X4's functions they call. Pins (build 9.00): the call site with its neighbourhood, the routed
//! and wrapped vfuncs, take and release control with their controller factory, and the getters the scope
//! satisfies. Other modules patch their own calls inside UniverseFrameUpdate, so this pins the call site's
//! neighbourhood only; the image test hashes the whole function. The table and the call's bytes are C's
//! (pilot_slots/pins.h: the tests read them by name).
use x4::Address;
use x4::data::{component_factory, defensible, player_controller, ship, universe};
use x4::image;
use x4::mem::{hash_ok_c, image_slice, own_slice};

use super::c_api;
use super::types::VT_SLOTS;

/// The routed vfuncs 6/7/10 (the PlayerController branches of vtable_copy.h).
const BRANCHES: u32 = 3;
/// The bytes of `call rel32` (an x86 instruction, not an X4 number).
const CALL_LENGTH: usize = 5;

/// UniverseFrameUpdate's call of the PlayerController update holds X4's own call (C's memcmp of
/// pslot_call_bytes at PSLOT_CALL_SITE: the 9.00 bytes, compared plain).
fn call_site_ok() -> bool {
    let site = &universe::proposed::site::FRAME_UPDATE_PLAYER_CONTROLLER_UPDATE_CALL;
    image::bytes_are(site.rva, own_slice(c_api::call_bytes().as_c(), CALL_LENGTH))
}

/// Pin `i` of C's table (pslot_pin_table: the tests read it by name) holds: its range hashes as pinned.
fn pin_holds(i: u32) -> bool {
    let size = c_api::pin_size(i);
    hash_ok_c(image_slice(image::p(c_api::pin_rva(i)), size as usize), c_api::pin_sha(i))
}

/// Branch `i`'s two prologue pieces (C's constants pslot_pro*) are X4's at their RVAs and the naked copy's at
/// its start, in a row (C's four memcmp, in order).
fn branch_ok(i: u32) -> bool {
    let a = own_slice(c_api::branch_a_bytes(i).as_c(), c_api::branch_a_length(i) as usize);
    let b = own_slice(c_api::branch_b_bytes(i).as_c(), c_api::branch_b_length(i) as usize);
    let copy = c_api::branch_code(i);
    image::bytes_are(c_api::branch_a(i), a)
        && image::bytes_are(c_api::branch_b(i), b)
        && own_slice(copy.as_c(), a.len()) == a
        && own_slice(copy.offset(a.len()).as_c(), b.len()) == b
}

/// Every check in C's order; the first failure sets pin_failed_rva.
fn verify() -> bool {
    if !call_site_ok() {
        c_api::set_pin_failed_rva(universe::proposed::site::FRAME_UPDATE_PLAYER_CONTROLLER_UPDATE_CALL.rva);
        return false;
    }
    for i in 0..c_api::pin_count() {
        if !pin_holds(i) {
            c_api::set_pin_failed_rva(c_api::pin_rva(i));
            return false;
        }
    }
    for i in 0..BRANCHES {
        if !branch_ok(i) {
            c_api::set_pin_failed_rva(c_api::branch_a(i));
            return false;
        }
    }
    let vtable = player_controller::global::VTABLE;
    for i in 0..VT_SLOTS {
        let entry = image::address(vtable.rva).offset(8 * i as usize);
        if entry.load_plain::<Address>().is_null() {
            c_api::set_pin_failed_rva(vtable.rva + 8 * i);
            return false;
        }
    }
    true
}

/// The pins hold (C's pslot_pins): checked once, the answer kept (pslot_pins_checked 1 / -1).
pub fn pins() -> bool {
    if c_api::pins_checked() == 0 {
        c_api::pins_checked_set(if verify() { 1 } else { -1 });
    }
    c_api::pins_checked() == 1
}

/// X4's functions the slots call, from the running image (C's pslot_use_image): the update, slots 33-36, take
/// and release, the routed vfuncs' entries and copies, the virtual players' factory and RNG word.
pub fn use_image() {
    c_api::fn_update_set(player_controller::proposed::function::UPDATE.entry());
    c_api::fn_upkeep_set(player_controller::function::FRAME_UPDATE.entry());
    c_api::fn_environment_set(player_controller::proposed::function::ENVIRONMENT.entry());
    c_api::fn_owner_set(player_controller::proposed::function::SET_OWNER.entry());
    c_api::fn_change_set(player_controller::proposed::function::ENVIRONMENT_CHANGE.entry());
    c_api::fn_take_set(defensible::proposed::function::TAKE_CONTROL.entry());
    c_api::fn_release_set(ship::proposed::function::RELEASE_CONTROL.entry());
    for i in 0..BRANCHES {
        c_api::fn_original_set(i, image::address(c_api::vf_original(i)));
        c_api::fn_agent_set(i, image::address(c_api::vf_base(i)));
        c_api::fn_player_set(i, c_api::branch_code(i));
        c_api::player_resume_set(i, image::address(c_api::branch_resume(i)));
    }
    c_api::factory_set(component_factory::function::CREATE.entry());
    c_api::rng_word_own();
}
