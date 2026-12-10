//! The aim dots and the HUD's lead marker of this client's own guns, presentation only. X4 draws a dot per gun
//! only when the controller's slot 16 says "a player's": inside X4's dot predicate it says so, and slots 11 and
//! 13 give the dot's two distances. Every other ask is X4's own.
use x4::Address;
use x4::c::Opaque;
use x4::data::weapon;
use x4::math::sqrtf;

use super::assist_resolve::slot_target;
use super::c_api;
use super::record_read::{gun_at, lease_of};
use super::state::{STATE, count};
use super::types::DOT_FAR;

/// This client's own slot (paim_own_slot; a test's override first).
pub fn own_slot() -> u32 {
    c_api::own_slot_override().unwrap_or_else(|| c_api::capture_slot())
}

/// One of our leased guns of this client's own slot, by its controller: the gun, or NULL (paim_own_gun).
pub fn own_gun(controller: Address) -> Address {
    let found = if c_api::aim_armed() != 0 && !controller.is_null() { gun_at(controller) } else { None };
    match found {
        Some((slot, _, gun)) if !gun.is_null() && slot == own_slot() => gun,
        _ => Address::NULL,
    }
}

/// The gun's range (its vtable's range slot): the barrel ray's distance when the ray hits nothing; 1 when not
/// readable (paim_gun_range; a test's override first).
fn gun_range(gun: Address) -> f32 {
    if let Some(range) = c_api::gun_range_override(gun) {
        return range;
    }
    if gun.is_null() {
        return 1.0;
    }
    let Some(vtable) = gun.read::<Address>().filter(|v| !v.is_null()) else {
        return 1.0;
    };
    match vtable.offset(weapon::slot::RANGE.offset()).read::<Address>().filter(|r| !r.is_null()) {
        Some(range) => c_api::call_range(range, gun),
        None => 1.0,
    }
}

/// Slot 16: yes for this client's own gun inside X4's dot predicate, and for a leased gun at the lead mark
/// (paim_player_answer; `from` = the caller's return address).
pub fn player(controller: Address, from: usize) -> u8 {
    if !controller.is_null() && x4::os::thread_id() == c_api::ui_thread() {
        if Opaque::of_value(controller.value()) == STATE.dot_for.get() && from == c_api::dot_ask_return() {
            return 1;
        }
        if from == c_api::hud_lead_return() && c_api::aim_armed() != 0 && lease_of(controller).is_some() {
            count(&STATE.counts.hud_leads);
            return 1;
        }
    }
    c_api::player_original(controller)
}

/// Slots 13 (target distance) and 11 at the dot's place and colour of this client's own gun; else X4's 1 m
/// (paim_distance_answer).
pub fn distance(controller: Address, target_distance: bool, from: usize) -> f32 {
    let site = if target_distance {
        from == c_api::dot_target_return() || from == c_api::dot_colour_return()
    } else {
        from == c_api::dot_reach_return()
    };
    let gun =
        if site && x4::os::thread_id() == c_api::ui_thread() { own_gun(controller) } else { Address::NULL };
    if gun.is_null() {
        return if target_distance {
            c_api::distance_original(controller)
        } else {
            c_api::reach_original(controller)
        };
    }
    count(&STATE.counts.dot_distances);
    if !target_distance {
        return gun_range(gun);
    }
    let target = slot_target(own_slot());
    if target.is_null() || !c_api::distance_set() {
        return DOT_FAR;
    }
    let Some(now) = c_api::fire_now() else {
        return DOT_FAR;
    };
    let d2 = c_api::distance(target, gun, now, 1);
    if d2.is_finite() && d2 >= 0.0 { sqrtf(d2) } else { DOT_FAR }
}

/// U::Weapon's draws_aim_dot, asked by the render for this client's own leased gun: X4's predicate with slot 16
/// saying yes (paim_dot_answer).
pub fn dot(gun: Address, from: usize) -> u8 {
    if !gun.is_null() && (from == c_api::dot_render_return() || from == c_api::dot_render2_return()) {
        if x4::os::thread_id() != c_api::ui_thread() {
            count(&STATE.counts.dot_elsewhere);
        } else if let Some(controller) = gun.offset(weapon::SHOOT_CONTROLLER).read::<Address>()
            && !controller.is_null()
            && own_gun(controller) == gun
        {
            count(&STATE.counts.dot_asks);
            STATE.dot_for.set(Opaque::of_value(controller.value()));
            let shown = c_api::dot_original(gun);
            STATE.dot_for.set(Opaque::NULL);
            if shown != 0 {
                count(&STATE.counts.dot_shown);
            }
            return shown;
        }
    }
    c_api::dot_original(gun)
}
