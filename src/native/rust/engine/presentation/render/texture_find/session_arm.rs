//! gate.texture_find's arming (C's txf_arm): the pins, our page and stubs (kept C), the two jumps, the note's site
//! first (a look without places misses, which is X4's search), then the look's. UI thread.
use core::ffi::CStr;

use x4::data::texture_table;
use x4::{CText, Ordering, image, os};

use super::c_api;
use super::copies_filter::holds;
use super::state::STATE;
use super::types::{JMP_REL32, JUMP_BYTES, LOOK, NOP, NOTE, SITE_BYTES, SITES, STUB_STRIDE};

/// The stage named `stage`.
pub fn stage(stage: &'static CStr) {
    STATE.stage.set(CText::of(stage));
}

/// Each site's jump to its stub on `page` (`jmp rel32` + nops).
fn jumps(page: x4::Address) -> [[u8; SITE_BYTES]; 2] {
    let mut patched = [[NOP; SITE_BYTES]; 2];
    for (i, &(rva, _)) in SITES.iter().enumerate() {
        let stub = page.offset(STUB_STRIDE * i).value() as isize;
        let end = image::address(rva).offset(JUMP_BYTES).value() as isize;
        // C's (int32_t)((intptr_t)stub - (intptr_t)(site + 5)): the low 32 bits (the page is in reach).
        let distance = stub.wrapping_sub(end) as i32;
        patched[i][0] = JMP_REL32;
        patched[i][1..JUMP_BYTES].copy_from_slice(&distance.to_le_bytes());
    }
    patched
}

/// Armed (or already): true. False with the stage naming why: "state", "pins", "page" or "busy".
pub fn arm() -> bool {
    if STATE.installed.get() != 0 {
        return true;
    }
    if c_api::stats_active() == 0 || image::base().is_null() || os::thread_id() != c_api::ui_thread() {
        stage(c"state");
        return false;
    }
    if !c_api::pins_ok() {
        c_api::set_pin_failed_rva(texture_table::proposed::function::FIND_BY_NAME.rva);
        stage(c"pins");
        return false;
    }
    if !c_api::page_write() {
        stage(c"page");
        return false;
    }
    let patched = jumps(c_api::page());
    STATE.patched.set(patched);
    STATE.failures.set(0);
    STATE.restored.set(0);
    STATE.any.swap(1, Ordering::SeqCst);
    let heads = [c_api::head(LOOK), c_api::head(NOTE)];
    if !c_api::switch(NOTE, &heads[NOTE], &patched[NOTE])
        || !c_api::switch(LOOK, &heads[LOOK], &patched[LOOK])
    {
        let (note, size) = SITES[NOTE];
        let back = holds(image::address(note), &heads[NOTE][..size])
            || c_api::switch(NOTE, &patched[NOTE], &heads[NOTE]);
        if back {
            STATE.any.swap(0, Ordering::SeqCst);
        }
        stage(c"busy");
        return false;
    }
    STATE.installed.set(1);
    STATE.intact.set(1);
    stage(c"armed");
    true
}
