//! Arming, once the pilot modules know the game's image: on the slots' near page the raise's stub (a jump to the
//! C hook that reads its return address) and trampoline (X4's first instruction, then on at +5); our three
//! game-plan handlers into the UI controller's second vtable; then the raise's entry jump by compare-and-swap.
use x4::{CText, image, patch};

use super::c_api;
use super::hooks_restore::swap_plans_out;
use super::pins_verify::pins;
use super::state::STATE;
use super::types::{HEAD, PLANS, STUB, TRAMPOLINE};

/// Refused with `why` (udscr_why), false.
fn refuse(why: &'static core::ffi::CStr) -> bool {
    STATE.why.set(CText::of(why));
    false
}

/// gate.undock_screen(1): true when the entry is hooked, now or before (udscr_arm).
pub fn arm() -> bool {
    if STATE.installed.get() != 0 {
        return true;
    }
    let base = c_api::image_base();
    if base.is_null() {
        return refuse(c"no_image");
    }
    if c_api::slots_page().is_null() {
        c_api::set_slots_page(c_api::slots_alloc_page());
        if c_api::slots_page().is_null() {
            return refuse(c"page");
        }
    }
    if !pins(base) {
        return refuse(c"pins");
    }
    let Some(page) = c_api::page() else {
        return refuse(c"page");
    };
    let raise = image::address_in(base, c_api::raise_rva());
    let written = page.write(|code| {
        code.jump_back(STUB, c_api::raise_hook())
            && code.trampoline(TRAMPOLINE, &c_api::head(), raise.offset(HEAD))
    });
    if !written {
        return refuse(c"protect");
    }
    let stub = c_api::slots_page().offset(STUB as usize);
    STATE.patched.set(patch::jump_bytes(patch::rel32(raise, stub)));
    let mut original = [None; PLANS];
    for (which, handler) in original.iter_mut().enumerate() {
        *handler = c_api::plan_handler_at(image::address_in(base, c_api::plan_rva(which as u32)));
    }
    STATE.plan_original.set(original);
    if c_api::swap_plans_in() == 0 {
        return refuse(c"plan");
    }
    STATE.plan_installed.set(1);
    if !patch::swap_block(base, c_api::raise_rva(), &c_api::head(), &STATE.patched.get()) {
        if swap_plans_out() {
            STATE.plan_installed.set(0);
        }
        return refuse(c"entry");
    }
    STATE.installed.set(1);
    STATE.why.set(CText::of(c"-"));
    true
}
