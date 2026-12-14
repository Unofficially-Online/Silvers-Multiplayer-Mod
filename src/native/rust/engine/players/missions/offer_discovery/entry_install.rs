//! Install and restore (C: ofd_pins, ofd_alloc_page, ofd_abs_jump, ofd_install, ofd_restore, ofd_intact): X4's
//! entry jumps to a page near it, whose stub jumps to ofd_entry and whose trampoline runs the entry's first
//! instructions and jumps back into X4.
use x4::patch::{CodePage, jump_bytes, rel32};
use x4::{Address, CText, image};

use super::c_api;
use super::types::{HEAD, HEAD_BYTES, PAGE, PATCH, ROUTINE, STUB, TRAMPOLINE};

/// The page search stops before this distance.
const SEARCH_SPAN: usize = 0x7000_0000;
/// Bytes of `mov rax, target; jmp rax`.
const ABSOLUTE_JUMP: usize = 12;

/// X4's entry of the routine.
fn routine() -> Address {
    Address::new(image::p(ROUTINE) as usize)
}

/// X4's code as pinned (the routine, its two predicates, the memory add), and the entry's head as the trampoline
/// copies it.
pub fn pins() -> bool {
    c_api::image_loaded()
        && c_api::routine_pinned()
        && x4::c::slice(routine().as_c().cast_const(), HEAD) == HEAD_BYTES
        && c_api::predicates_pinned()
}

/// A page within half a 32-bit jump's reach of the routine, for the stub and the trampoline; null when none.
fn alloc_page() -> *mut u8 {
    let reach = |page: CodePage<PAGE>| {
        let d = (page.as_c() as i64).wrapping_sub(routine().value() as i64);
        d > i64::from(i32::MIN / 2) && d < i64::from(i32::MAX / 2)
    };
    let base = Address::new(image::base() as usize);
    CodePage::<PAGE>::near_in(base, ROUTINE, SEARCH_SPAN, reach).map_or(core::ptr::null_mut(), CodePage::as_c)
}

/// `mov rax, target; jmp rax`.
fn absolute_jump(target: usize) -> [u8; ABSOLUTE_JUMP] {
    let mut bytes = [0u8; ABSOLUTE_JUMP];
    bytes[..2].copy_from_slice(&[0x48, 0xb8]);
    bytes[2..10].copy_from_slice(&(target as u64).to_le_bytes());
    bytes[10..].copy_from_slice(&[0xff, 0xe0]);
    bytes
}

/// Points the routine's entry at the page; true when it is ours, else false with the reason in ofd_why.
pub fn install() -> bool {
    if c_api::installed() {
        return true;
    }
    if !pins() {
        c_api::why_set(CText::of(c"pins"));
        return false;
    }
    if c_api::page().is_null() {
        c_api::page_set(alloc_page());
    }
    let Some(page) = CodePage::<PAGE>::from_c(c_api::page()) else {
        c_api::why_set(CText::of(c"page"));
        return false;
    };
    let written = page.write(|w| {
        w.fill_int3(0, PAGE as u32)
            && w.copy(STUB as u32, &absolute_jump(c_api::entry_address()))
            && w.copy(TRAMPOLINE as u32, &HEAD_BYTES)
            && w.copy((TRAMPOLINE + HEAD) as u32, &absolute_jump(routine().value() + HEAD))
    });
    if !written {
        c_api::why_set(CText::of(c"page"));
        return false;
    }
    let stub = Address::new(page.as_c() as usize + STUB);
    let patched: [u8; PATCH] = jump_bytes(rel32(routine(), stub));
    c_api::patched_set(&patched);
    c_api::counters_clear();
    if !c_api::entry_swap(&HEAD_BYTES[..PATCH], &patched) {
        c_api::why_set(CText::of(c"entry"));
        return false;
    }
    c_api::installed_set(true);
    c_api::why_set(CText::of(c"-"));
    true
}

/// X4's entry back; ofd_why says "restore" when the bytes were not ours any more.
pub fn restore() {
    if c_api::installed() && c_api::entry_swap(&c_api::patched(), &HEAD_BYTES[..PATCH]) {
        c_api::installed_set(false);
        c_api::why_set(CText::of(c"off"));
    } else if c_api::installed() {
        c_api::why_set(CText::of(c"restore"));
    }
}

/// The entry is ours, or the hook is off.
pub fn intact() -> bool {
    !c_api::installed() || x4::c::slice(routine().as_c().cast_const(), PATCH) == c_api::patched()
}
