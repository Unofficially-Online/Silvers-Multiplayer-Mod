//! Our page near the entries: each entry's stub (a jump to its hook) and trampoline (X4's seven bytes, then the
//! jump back after them), the two transform stubs; the page found, written and compared (C: scw_code,
//! scw_reach_one, scw_reach, scw_alloc_page, scw_write_page, scw_page_ok; safe_pos_order's scheme).
use x4::Address;
use x4::image::address;

use super::c_api::{self, ENTRY_RVAS, RESUME_RVAS, STUBS, hook_code};
use super::state::STATE;
use super::types::{ABSOLUTE_JUMP_HEAD, CODE, ENTRIES, INT3, ORIGINAL, PAGE, REACH_MARGIN, TRAMP};
use super::types::{STEER_TRAMP, XFORM_SITES, XFORM_STRIDE, XFORM_STUB};

/// `jmp [rip+0]; dq target` at `at` of `out` (safe_pos_order's spo_jump_to).
fn put_jump(out: &mut [u8; CODE], at: u32, target: usize) {
    let at = at as usize;
    out[at..at + ABSOLUTE_JUMP_HEAD.len()].copy_from_slice(&ABSOLUTE_JUMP_HEAD);
    let word = at + ABSOLUTE_JUMP_HEAD.len();
    out[word..word + 8].copy_from_slice(&(target as u64).to_le_bytes());
}

/// X4's seven bytes, then the jump back to `resume`, at `at` of `out`.
fn put_trampoline(out: &mut [u8; CODE], at: u32, resume: Address) {
    let at = at as usize;
    out[at..at + ORIGINAL.len()].copy_from_slice(&ORIGINAL);
    put_jump(out, (at + ORIGINAL.len()) as u32, resume.value());
}

/// The page's code: int3 everywhere, the route stub and trampoline, the transform stubs, the steering stub and
/// trampoline, in C's order (C's scw_code).
pub fn page_code() -> [u8; CODE] {
    let mut out = [INT3; CODE];
    put_jump(&mut out, STUBS[0], hook_code(false).address().value());
    put_trampoline(&mut out, TRAMP, address(RESUME_RVAS[0]));
    for i in 0..XFORM_SITES {
        let hook = c_api::xform_hook_code(i as u32).map_or(0, |code| code.address().value());
        put_jump(&mut out, XFORM_STUB + XFORM_STRIDE * i as u32, hook);
    }
    put_jump(&mut out, STUBS[1], hook_code(true).address().value());
    put_trampoline(&mut out, STEER_TRAMP, address(RESUME_RVAS[1]));
    out
}

/// Entry `i`'s rel32 from the end of its five-byte jump to `target`, uncut.
pub fn entry_distance(i: usize, target: Address) -> i64 {
    (target.value() as i64).wrapping_sub(address(ENTRY_RVAS[i]).value() as i64 + 5)
}

/// Both entries reach their stubs on a page at `page` with room to spare (C's scw_reach).
pub fn page_reaches(page: Address) -> bool {
    (0..ENTRIES).all(|i| {
        let d = entry_distance(i, page.offset(STUBS[i] as usize));
        d > i64::from(i32::MIN) + REACH_MARGIN && d < i64::from(i32::MAX) - REACH_MARGIN
    })
}

/// A fresh page both entries reach, searched outward from the route entry's 64 KiB block; NULL when none (C's
/// scw_alloc_page).
pub fn find_page() -> Address {
    c_api::alloc_page_near(PAGE, page_reaches)
}

/// The page written: int3 over all of it, then the code (C's scw_write_page through the core's write session).
pub fn write_page() -> bool {
    let code = page_code();
    c_api::write_page(STATE.page.get(), |writer| writer.fill_int3(0, PAGE as u32) && writer.copy(0, &code))
}

/// The page holds the code it should (C's scw_page_ok: false without a page).
pub fn page_ok() -> bool {
    let page = STATE.page.get();
    if page.is_null() {
        return false;
    }
    let want = page_code();
    page.load_plain::<[u8; CODE]>() == want
}
