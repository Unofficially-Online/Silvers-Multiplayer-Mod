//! The autopilot bar's two call sites and the flight hold's stop site: their pins and their installs on the
//! slots' near page (a stub that jumps to our hook, a call to it at X4's site, a short jump past X4's call).
//! X4's numbers are still C's (pilot_death/c_kept_autopilot_bar.h), read by name.
use core::ffi::c_void;

use x4::data::player_controller::proposed::function::{AGENT_HAS_AUTHORITY, TAKE_FLIGHT};
use x4::hook::Code;
use x4::mem::{hash_ok_c, image_slice};
use x4::patch::{self, CodePage};
use x4::{Address, CText, image};

use super::c_api;
use super::entry_sites::PAGE_BYTES;

/// `call rel32` (an x86 opcode, not an X4 number).
const CALL: u8 = 0xe8;
/// `jmp rel8` (an x86 opcode).
const JUMP_SHORT: u8 = 0xeb;
/// `call [reg + disp32]`: the two bytes `ff 90` (x86).
const CALL_INDIRECT: [u8; 2] = [0xff, 0x90];
/// `mov rax, [rcx]` after the bar's test (x86 bytes X4's sites carry).
const LOAD_TABLE: [u8; 3] = [0x48, 0x8b, 0x01];
/// The bytes of `call rel32` (x86).
const CALL_BYTES: u32 = 5;
/// A stub's room on the page: `int3` over it before the jump (C's memset 0x20).
const STUB_ROOM: u32 = 0x20;
/// The largest vtable offset a bar site's call may carry (C's sanity bound, not an X4 number).
const DISP_MAX: i32 = 0x2000;

/// The pins of the HUD's autopilot on and off routines hold (C's pvehk_bar_pins).
pub fn pins() -> bool {
    holds(c_api::bar_show_fn(), c_api::bar_show_fn_size(), c_api::bar_show_fn_sha())
        && holds(c_api::bar_hide_fn(), c_api::bar_hide_fn_size(), c_api::bar_hide_fn_sha())
}

/// The image's bytes at `rva` hash as pinned.
fn holds(rva: u32, size: u32, sha: CText) -> bool {
    hash_ok_c(image_slice(image::p(rva), size as usize), sha.as_ptr())
}

/// The 9.00 RVA the `call rel32` at `site` of pilot native's image calls (C's pvehk_hold_target).
fn call_target(site: u32) -> u32 {
    let rel = image::address_in(c_api::native_base(), site).offset(1).load_plain::<i32>();
    image::rel(site + CALL_BYTES, rel)
}

/// The byte of pilot native's image at `rva`.
fn byte_at(rva: u32) -> u8 {
    image::address_in(c_api::native_base(), rva).load_plain::<u8>()
}

/// The stop's site calls X4's authority check and its take as pinned: a stub to our stop hook, the site's
/// call to it and a short jump past X4's take (C's pvehk_hold_stop_install).
pub fn hold_stop_install() -> bool {
    let site = c_api::hold_stop_site();
    let take_call = c_api::hold_take_call();
    let at = image::address_in(c_api::native_base(), site);
    let middle = c_api::hold_stop_middle().load_plain::<[u8; 6]>();
    if byte_at(site) != CALL
        || call_target(site) != AGENT_HAS_AUTHORITY.rva
        || at.offset(CALL_BYTES as usize).load_plain::<[u8; 6]>() != middle
        || byte_at(site + take_call) != CALL
        || call_target(site + take_call) != TAKE_FLIGHT.rva
    {
        return false;
    }
    let stub_offset = c_api::hold_take_stub();
    if !write_stub(stub_offset, c_api::hold_stop_hook()) {
        return false;
    }
    let original = at.load_plain::<[u8; 7]>();
    c_api::hold_stop_original().store_plain(original);
    let call = patch::call_bytes(rel_to_stub(at, stub_offset));
    let mut patched = [0u8; 7];
    patched[..5].copy_from_slice(&call);
    patched[5] = JUMP_SHORT;
    patched[6] = (c_api::hold_stop_past() - 7) as u8;
    c_api::hold_stop_patched().store_plain(patched);
    patch::swap_block(c_api::native_base(), site, &original, &patched)
}

/// One bar site (show or hide): X4's bytes as pinned, its call's vtable offset kept, a stub to `hook`, the
/// site's call to it and a short jump past X4's call (C's pvehk_bar_site_install).
pub fn bar_site_install(
    site: u32,
    stub_offset: u32,
    hook: *mut c_void,
    disp: Address,
    patched_at: Address,
) -> bool {
    let at = image::address_in(c_api::native_base(), site);
    let original = c_api::bar_original().load_plain::<[u8; 8]>();
    let call = c_api::bar_call();
    if c_api::page().is_null()
        || at.load_plain::<[u8; 8]>() != original
        || at.offset(8).load_plain::<[u8; 3]>() != LOAD_TABLE
        || at.offset(call as usize).load_plain::<[u8; 2]>() != CALL_INDIRECT
    {
        return false;
    }
    let offset = at.offset(call as usize + 2).load_plain::<i32>();
    disp.store_plain(offset);
    if !(0..=DISP_MAX).contains(&offset) || offset & 7 != 0 {
        return false;
    }
    if !write_stub(stub_offset, hook) {
        return false;
    }
    let mut patched = [0u8; 8];
    patched[..5].copy_from_slice(&patch::call_bytes(rel_to_stub(at, stub_offset)));
    patched[5] = JUMP_SHORT;
    patched[6] = (c_api::bar_past() - 7) as u8;
    patched[7] = original[7];
    patched_at.store_plain(patched);
    patch::swap_block(c_api::native_base(), site, &original, &patched)
}

/// `int3` over the stub's room, then the absolute jump to `hook`, in one write of the slots' near page.
fn write_stub(stub_offset: u32, hook: *mut c_void) -> bool {
    let Some(page) = CodePage::<PAGE_BYTES>::from_c(c_api::page().as_c()) else {
        return false;
    };
    let Some(hook) = Code::from_c(hook) else {
        return false;
    };
    page.write(|out| out.fill_int3(stub_offset, STUB_ROOM) && out.jump(stub_offset, hook))
}

/// The displacement from the end of a 5-byte call at `at` to the stub at `stub_offset`.
fn rel_to_stub(at: Address, stub_offset: u32) -> i64 {
    patch::rel32(at, c_api::page().offset(stub_offset as usize))
}
