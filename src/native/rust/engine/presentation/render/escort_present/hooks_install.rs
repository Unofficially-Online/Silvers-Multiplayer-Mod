//! Arming: the stubs and the trampoline on our near page, then the test's entry jump and the map colour's two calls,
//! each written by one 16-byte compare-and-swap.
use x4::data::component;
use x4::hook::Code;
use x4::patch::{self, CodeWriter};
use x4::{CText, Ordering, image};

use super::c_api;
use super::hooks_restore::restore;
use super::owners_resolve::{map_own, rel_own};
use super::pins_verify::{MAP_CALLS, pins};
use super::state::STATE;
use super::types::{
    MAP_SITES, MAP_STUB, OwnTest, PAGE_BYTES, PATCH_BYTES, REL_STUB, REL_TRAMPOLINE, STUBS_BYTES,
};

/// Records why the arming refused; always false (esc_why).
fn refuse(why: &'static core::ffi::CStr) -> bool {
    STATE.why.set(CText::of(why));
    false
}

/// The page's bytes: int3 over the stubs' room, the test's stub, its trampoline (X4's first instruction, then
/// back into the test), the map colour's stub (C's writes between the two protections).
fn stubs_write(code: &mut CodeWriter<PAGE_BYTES>) -> bool {
    let resume =
        image::address_in(c_api::image_base(), component::proposed::function::IS_OWN_PROPERTY_FOR_UI.rva)
            .offset(PATCH_BYTES);
    code.fill_int3(0, STUBS_BYTES)
        && code.jump(REL_STUB, Code::of::<OwnTest>(rel_own))
        && code.copy(REL_TRAMPOLINE, &c_api::rel_entry_bytes())
        && code.jump_back(REL_TRAMPOLINE + PATCH_BYTES as u32, resume)
        && code.jump(MAP_STUB, Code::of::<OwnTest>(map_own))
}

/// Arms the two colour hooks once; true when armed, false with the reason in the status (esc_arm).
pub fn arm() -> bool {
    if STATE.armed.is_set() {
        return true;
    }
    if !pins() {
        return refuse(c"pins");
    }
    if STATE.page.get().is_none() {
        STATE.page.set(c_api::page_alloc());
    }
    let Some(page) = STATE.page.get() else {
        return refuse(c"page");
    };
    if !page.write(stubs_write) {
        return refuse(c"protect");
    }
    STATE.sets.store(0, Ordering::Relaxed);
    STATE.map_hits.store(0, Ordering::Relaxed);
    STATE.rel_hits.store(0, Ordering::Relaxed);
    STATE.why.set(CText::of(c"-"));
    let base = c_api::image_base();
    let test = component::proposed::function::IS_OWN_PROPERTY_FOR_UI.rva;
    let stub = page.address_at(REL_STUB).expect("esc_page");
    let rel_patched = patch::jump_bytes(patch::rel32(image::address_in(base, test), stub));
    STATE.rel_patched.set(rel_patched);
    if !patch::swap_block(base, test, &c_api::rel_entry_bytes(), &rel_patched) {
        return refuse(c"rel_entry");
    }
    STATE.rel_installed.set(true);
    let map_stub = page.address_at(MAP_STUB).expect("esc_page");
    for (i, site) in MAP_CALLS.into_iter().enumerate().take(MAP_SITES) {
        let mut original = STATE.map_original.get();
        original[i] = image::bytes_in::<PATCH_BYTES>(base, site);
        STATE.map_original.set(original);
        let mut patched = STATE.map_patched.get();
        patched[i] = patch::call_bytes(patch::rel32(image::address_in(base, site), map_stub));
        STATE.map_patched.set(patched);
        if !patch::swap_block(base, site, &original[i], &patched[i]) {
            STATE.why.set(CText::of(c"map_call"));
            restore();
            return false;
        }
        STATE.map_installed[i].set(true);
    }
    STATE.armed.set(true);
    true
}
