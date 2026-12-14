//! Arming: the stubs and trampolines on our near page, then the three entries' jumps, each written by one 16-byte
//! compare-and-swap (relation answer, icon colour, getElapsedTime: C's order).
use x4::patch::{self, CodeWriter};
use x4::{CText, Ordering, image};

use super::c_api;
use super::hooks_restore::restore;
use super::pins_verify::{ELAPSED_ENTRY, ICON_ENTRY, RELATION_ENTRY, pins};
use super::state::STATE;
use super::types::{
    ELAPSED_HEAD, ELAPSED_STUB, ELAPSED_TRAMPOLINE, ICON_HEAD, ICON_STUB, ICON_TRAMPOLINE, PAGE_BYTES,
    PAGE_USED, PATCH_BYTES, RELATION_HEAD, RELATION_STUB, RELATION_TRAMPOLINE,
};

/// Records why the arming refused; always false (pcol_why).
fn refuse(why: &'static core::ffi::CStr) -> bool {
    STATE.why.set(CText::of(why));
    false
}

/// The page's bytes: int3 over the used part, then per entry its stub (a jump to its hook) and its trampoline (the
/// entry's first instructions, then the jump back) (pcol_write_page).
fn page_write(code: &mut CodeWriter<PAGE_BYTES>) -> bool {
    let base = c_api::image_base();
    code.fill_int3(0, PAGE_USED)
        && code.jump(RELATION_STUB, c_api::relation_hook_code())
        && code.trampoline(
            RELATION_TRAMPOLINE,
            &c_api::relation_head::<RELATION_HEAD>(),
            image::address_in(base, RELATION_ENTRY).offset(RELATION_HEAD),
        )
        && code.jump(ELAPSED_STUB, c_api::elapsed_hook_code())
        && code.trampoline(
            ELAPSED_TRAMPOLINE,
            &c_api::elapsed_head::<ELAPSED_HEAD>(),
            image::address_in(base, ELAPSED_ENTRY).offset(ELAPSED_HEAD),
        )
        && code.jump(ICON_STUB, c_api::icon_hook_code())
        && code.trampoline(
            ICON_TRAMPOLINE,
            &c_api::icon_head::<ICON_HEAD>(),
            image::address_in(base, ICON_ENTRY).offset(ICON_HEAD),
        )
}

/// The `jmp rel32` from the entry at `rva` to the page's byte at `stub` (pcol_jump).
fn jump_to_stub(rva: u32, stub: u32) -> [u8; PATCH_BYTES] {
    let page = c_api::page().expect("pcol_page");
    let to = page.address_at(stub).expect("pcol_page stub");
    patch::jump_bytes(patch::rel32(image::address_in(c_api::image_base(), rva), to))
}

/// The session's counters, flags and texts back to their start (C's resets after the page is written).
fn counters_reset() {
    for counter in [
        &STATE.icon_kept,
        &STATE.icon_hits,
        &STATE.relation_held,
        &STATE.relation_hits,
        &STATE.inject_failed,
        &STATE.injected,
        &STATE.checks,
        &STATE.sets,
    ] {
        counter.store(0, Ordering::Relaxed);
    }
    STATE.hud_refused.set(false);
    STATE.hud_ok.store(0, Ordering::Relaxed);
    STATE.error.set_at(0, 0);
    STATE.why.set(CText::of(c"-"));
}

/// Undoes a refused entry: the reason, every entry back, unarmed; always false.
fn entry_refused(why: &'static core::ffi::CStr) -> bool {
    STATE.why.set(CText::of(why));
    restore();
    STATE.armed.set(false);
    false
}

/// Arms the three entries once; true when armed, false with the reason in the status (pcol_arm).
pub fn arm() -> bool {
    if STATE.armed.is_set() {
        return true;
    }
    if STATE.chunk_size.get() == 0 {
        return refuse(c"unconfigured");
    }
    if c_api::lua_api_resolve() == 0 {
        return refuse(c"lua_api");
    }
    if !pins() {
        return refuse(c"pins");
    }
    if c_api::page().is_none() {
        c_api::page_set(c_api::page_alloc());
    }
    let Some(page) = c_api::page() else {
        return refuse(c"page");
    };
    if !page.write(page_write) {
        return refuse(c"protect");
    }
    counters_reset();
    let base = c_api::image_base();
    STATE.relation_patched.set(jump_to_stub(RELATION_ENTRY, RELATION_STUB));
    STATE.icon_patched.set(jump_to_stub(ICON_ENTRY, ICON_STUB));
    STATE.elapsed_patched.set(jump_to_stub(ELAPSED_ENTRY, ELAPSED_STUB));
    // The hooks' own test: set before the first entry turns.
    STATE.armed.set(true);
    let relation_head = c_api::relation_head::<PATCH_BYTES>();
    if !patch::swap_block(base, RELATION_ENTRY, &relation_head, &STATE.relation_patched.get()) {
        return entry_refused(c"rel4_entry");
    }
    STATE.relation_installed.set(true);
    if !patch::swap_block(base, ICON_ENTRY, &c_api::icon_head::<PATCH_BYTES>(), &STATE.icon_patched.get()) {
        return entry_refused(c"map_entry");
    }
    STATE.icon_installed.set(true);
    if !patch::swap_block(
        base,
        ELAPSED_ENTRY,
        &c_api::elapsed_head::<PATCH_BYTES>(),
        &STATE.elapsed_patched.get(),
    ) {
        return entry_refused(c"elapsed_entry");
    }
    STATE.elapsed_installed.set(true);
    true
}
