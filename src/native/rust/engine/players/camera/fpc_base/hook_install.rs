//! Arming: the stub and the trampoline on our near page, the entry's jump by one 16-byte compare-and-swap, then
//! the UI camera's part (kept in C).
use core::ffi::c_int;

use x4::data::{component, first_person_controller as fpc_class, universe};
use x4::patch::{self, CodeWriter};
use x4::{CText, image};

use super::c_api;
use super::pins_verify::{COPY_ENTRY, pins};
use super::state::STATE;
use super::types::{MODE_OBSERVE, MODE_OFF, MODE_ON, PAGE_BYTES, PATCH_BYTES, STUB, TRAMPOLINE};

/// Records why the arming refused; always false (fpcb_why).
fn refuse(why: &'static core::ffi::CStr) -> bool {
    STATE.why.set(CText::of(why));
    false
}

/// The page's bytes: the stub (a jump to the copy hook) and the trampoline: X4's stack reserve, its load of the
/// universe as `mov rax,&universe; mov rax,[rax]`, the jump back past them.
fn page_write(code: &mut CodeWriter<PAGE_BYTES>) -> bool {
    let base = c_api::image_base();
    let universe = image::address_in(base, universe::global::INSTANCE.rva);
    let load_at = TRAMPOLINE + c_api::SUB_RSP.len() as u32;
    let mov = c_api::mov_rax(universe);
    let load_end = load_at + mov.len() as u32;
    let back_at = load_end + c_api::LOAD_RAX.len() as u32;
    code.jump(STUB, c_api::copy_hook_code())
        && code.copy(TRAMPOLINE, &c_api::SUB_RSP)
        && code.copy(load_at, &mov)
        && code.copy(load_end, &c_api::LOAD_RAX)
        && code.jump_back(back_at, image::address_in(base, fpc_class::proposed::COPY_CAMERA_BASE_RESUME))
}

/// gate.fpc_base(1) on, (2) observe, before the first tick on the frame thread; when armed, only the mode
/// changes (fpcb_arm).
pub fn arm(mode: c_int) -> bool {
    if STATE.installed.is_set() {
        if mode == MODE_ON || mode == MODE_OBSERVE {
            STATE.mode.set(mode);
        }
        return STATE.mode.get() == mode;
    }
    if mode != MODE_ON && mode != MODE_OBSERVE {
        return refuse(c"mode");
    }
    let base = c_api::image_base();
    if c_api::stats_issued() != 0 || base.is_null() {
        return refuse(if c_api::stats_issued() != 0 { c"late" } else { c"no_image" });
    }
    if !pins(base) {
        return refuse(c"pins");
    }
    if STATE.page.get().is_none() {
        STATE.page.set(c_api::page_alloc());
    }
    let Some(page) = STATE.page.get() else {
        return refuse(c"page");
    };
    if !page.write(page_write) {
        return refuse(c"protect");
    }
    STATE.seat.set(image::address_in(base, component::proposed::pin::SEAT_UI_ANCHOR.rva).as_c_fn());
    let stub = page.address_at(STUB).expect("fpcb_page");
    let patched = patch::jump_bytes(patch::rel32(image::address_in(base, COPY_ENTRY), stub));
    STATE.patched.set(patched);
    STATE.mode.set(mode);
    if !patch::swap_block(base, COPY_ENTRY, &c_api::head::<PATCH_BYTES>(), &patched) {
        STATE.mode.set(MODE_OFF);
        return refuse(c"entry");
    }
    STATE.installed.set(true);
    STATE.why.set(CText::of(c"-"));
    c_api::ui_arm();
    true
}
