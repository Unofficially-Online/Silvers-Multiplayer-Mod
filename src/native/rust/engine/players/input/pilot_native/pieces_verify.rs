//! Every piece in place, and the check of a live pass: the invariants the pieces rely on (frame thread).
use x4::c::is;
use x4::{Address, CText, image};

use super::c_api::{self, *};
use super::changed_write::fail_changed;
use super::types::{
    AUTOPILOT, CONTEXTS_REQUESTED, DEACTIVATIONS, FLIGHT, HIGHWAY, PATCH_COUNT, ROUTED_SLOTS, STOP_IN_MENU,
};
use super::{fail, load_byte, read_input, read_ship, stock};

/// pnat_intact: the routers, the entry patches and our SPACE entry in place (found again: the vector may grow).
pub fn intact() -> bool {
    let mut i = 0;
    while is(routers_used()) && i < ROUTED_SLOTS {
        if !is(router_installed(i)) || is(router_moved(i)) {
            return false;
        }
        i += 1;
    }
    for i in 0..PATCH_COUNT as u32 {
        if is(patch_used(i)) && (!is(patch_installed(i)) || is(patch_moved(i))) {
            return false;
        }
    }
    let (found, entry) = find_own_space(c_api::input());
    if found != 1 || count_x4_space(c_api::input()) != 0 {
        return false;
    }
    set_vector_entry(entry);
    true
}

/// The input object is still the one held (C's `read_local(X4B(pnat_base, PNAT_INPUT), &input, 8) && input ==
/// pnat_input`).
fn input_held() -> bool {
    read_input() == Some(c_api::input())
}

/// The controller and its ship are still the ones held.
fn controller_held(controller: Address) -> bool {
    !controller.is_null() && controller == c_api::controller() && read_ship(controller) == Some(c_api::ship())
}

/// Stock mode's part of a live pass: slot 1 on foot, the replayed flight control, the held objects.
fn check_stock(controller: Address, controls: &Controls) -> bool {
    // A dead slot 1 has neither flight control nor its controller (players/slots/pilot_death.h).
    let dead = is(slot_dead(0));
    if is(foot_armed()) && !dead {
        let foot = foot_check(controller);
        if foot < 0 {
            return fail(foot_why());
        }
        if foot == 2 && !is(vehicle_adopt(issued(), controller)) {
            return fail(vehicle_why()); // another vehicle: slot 1's ship now
        }
        if foot == 1 {
            if !input_held() {
                return fail_changed(controller, i32::from(dead), 1);
            }
            return true;
        }
    }
    if !dead && flight_seen() != stock_flight() && !is(foot_flight_grace(issued())) {
        return fail(CText::of(c"stock_flight_drift"));
    }
    if (!dead && !controller_held(controller)) || !input_held() {
        return fail_changed(controller, i32::from(dead), 0);
    }
    set_stop_in_menu(u32::from(load_byte(&STOP_IN_MENU)));
    if controls.held_by_ui() {
        count_ui_pass();
    }
    true
}

/// pnat_check: one live pass (start-1 .. stop): every invariant the pieces rely on; false failed.
pub fn check(controller: Address, controls: Controls) -> bool {
    count_pass();
    let failed_stage = fail_stage();
    if !failed_stage.is_null() {
        return fail(failed_stage);
    }
    if !intact() {
        return fail(CText::of(c"native_patch_lost"));
    }
    set_flight_seen(u32::from(load_byte(&FLIGHT)));
    if stock() {
        return check_stock(controller, &controls);
    }
    if flight_seen() != 0 {
        return fail(CText::of(c"native_flight_control"));
    }
    if image::load_value_in::<u64>(base(), &AUTOPILOT) != 0 {
        return fail(CText::of(c"native_autopilot"));
    }
    if load_byte(&HIGHWAY) != 0 {
        return fail(CText::of(c"native_highway"));
    }
    if !controller_held(controller) || !input_held() {
        return fail(CText::of(c"native_controller_changed"));
    }
    let natural = authority_stock(controller);
    set_natural(u32::from(natural));
    if natural == 0 {
        return fail(CText::of(c"native_authority"));
    }
    let assist = assist_of(controller);
    set_assist(u32::from(assist));
    if assist == 0 {
        return fail(CText::of(c"native_assist_off"));
    }
    if !is(player_quiet()) {
        return fail(CText::of(c"native_player_activity"));
    }
    set_stop_in_menu(u32::from(load_byte(&STOP_IN_MENU))); // local throttle only: reported, not a stop
    if controls.held_by_ui() {
        count_ui_pass();
    }
    true
}

/// pnat_ui_hold: a menu, the map or another view holds controls on this client.
pub fn ui_hold() -> bool {
    if is(controls_owned()) {
        return is(controls_ui_hold());
    }
    let base = base();
    let Some(count) = image::address_in(base, DEACTIVATIONS.rva).read::<u32>() else {
        return true;
    };
    let Some(requested) = image::address_in(base, CONTEXTS_REQUESTED.rva).read::<u8>() else {
        return true;
    };
    count != 0 || requested == 0
}
