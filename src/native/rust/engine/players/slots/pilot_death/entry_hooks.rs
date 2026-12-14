//! Caller-specific fades and seat menus. Every client makes the same conversation decision.
use x4::c::Opaque;
use x4::data::{conversation_manager, player::proposed, renderer};
use x4::{Address, image};

use super::c_api;
use super::entry_sites::{FADE, MENU};

/// Map the return address back to the reference build, even with a test image.
fn caller(ret: Address) -> usize {
    image::rva900(ret.value().wrapping_sub(c_api::native_base().value()))
}

/// Eject, suited entry, and teleport when its own pin held.
fn fade_site(ret: Address) -> bool {
    let at = caller(ret);
    let test = c_api::fade_site_test();
    if test >= 0 {
        return test != 0;
    }
    at == proposed::EJECT_FADE_RETURN as usize
        || at == proposed::ENTER_SHIP_FADE_RETURN as usize
        || (c_api::tele_fade_site() != 0 && at == proposed::UPDATE_FADE_RETURN as usize)
}

/// Keep X4's four floating arguments and five stack words intact across the caller check.
#[allow(clippy::too_many_arguments)]
pub extern "C" fn fade(
    out: f64,
    incoming: f64,
    hold: f64,
    now: f64,
    a5: u64,
    a6: u64,
    a7: u64,
    a8: u64,
    a9: u64,
    ret: Address,
) -> Opaque {
    let site = fade_site(ret);
    let target = FADE.target(c_api::fade_original());
    if site {
        if c_api::scope_slot().max(1) != c_api::capture_slot().max(1) {
            c_api::fades_kept_add();
            let state = image::address_in(c_api::native_base(), renderer::global::FADE_STATE.rva);
            return Opaque::of_value(state.value());
        }
        c_api::fades_shown_add();
    }
    let original: extern "C" fn(f64, f64, f64, f64, u64, u64, u64, u64, u64) -> Opaque =
        target.as_c_fn().expect("fade");
    original(out, incoming, hold, now, a5, a6, a7, a8, a9)
}

/// Only a live, non-idle manager can have a conversation the seat change would cancel.
pub fn running(base: Address) -> Option<Address> {
    if base.is_null() {
        return None;
    }
    let up = image::address_in(base, conversation_manager::global::SYSTEM_UP.rva);
    if up.read::<u64>()? == 0 {
        return None;
    }
    let slot = image::address_in(base, conversation_manager::global::INSTANCE_38F0A60.rva);
    let manager = slot.read::<Address>()?;
    if manager.is_null() {
        return None;
    }
    let state = manager.offset(conversation_manager::STATE).read::<i32>()?;
    (state != 1).then_some(manager)
}

/// Cancel without forcing, through the test override or X4's own manager.
pub fn cancel(base: Address, manager: Opaque) -> u8 {
    let call: extern "C" fn(Opaque, u8) -> u8 = c_api::cancel_override().as_c_fn().unwrap_or_else(|| {
        let entry = image::address_in(base, conversation_manager::proposed::function::CANCEL.rva);
        entry.as_c_fn().expect("cancel conversation")
    });
    call(manager, 0)
}

/// Both seating ranges exclude the end. Docked seating has one additional return site.
fn menu_site(ret: Address) -> bool {
    let at = caller(ret);
    let test = c_api::menu_site_test();
    if test >= 0 {
        return test != 0;
    }
    let helper = proposed::function::SEAT_HELPER.rva as usize..proposed::SEAT_HELPER_END as usize;
    let seat = proposed::function::ENTER_CONTROL_POSITION.rva as usize..proposed::SEAT_END as usize;
    helper.contains(&at) || seat.contains(&at) || at == proposed::DOCKED_SEAT_MENU_RETURN as usize
}

/// Preserve another player's conversation. Cancel our own on every client before testing local ownership.
fn keep_conversation(slot: u32) -> bool {
    if c_api::menu_conv() == 0 {
        return false;
    }
    let Some(manager) = running(c_api::native_base()) else {
        return false;
    };
    let owner = if c_api::conv_owner() == 0 { 1 } else { c_api::conv_owner() };
    if owner != slot {
        c_api::menu_conv_kept_add();
        return true;
    }
    cancel(c_api::native_base(), Opaque::of_value(manager.value()));
    c_api::menu_conv_cancelled_add();
    false
}

/// The seated player's client alone opens the menu at a seating site.
pub fn menu(name: Opaque, ret: Address) {
    let site = menu_site(ret);
    let target = MENU.target(c_api::menu_original());
    if site {
        let slot = c_api::scope_slot().max(1);
        let own = c_api::capture_slot().max(1);
        if keep_conversation(slot) || slot != own {
            c_api::menus_kept_add();
            return;
        }
        c_api::menus_shown_add();
    }
    let original: extern "C" fn(Opaque) = target.as_c_fn().expect("open menu");
    original(name);
}
