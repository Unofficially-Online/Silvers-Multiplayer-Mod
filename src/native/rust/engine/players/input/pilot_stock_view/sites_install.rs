//! Install, check and restore (C: pview_tramp, pview_unwind, pview_cas, pview_alloc_page, pview_install,
//! pview_intact, pview_uninstall). The page and the installed flag are C's (c_shared.h): the tests free the page
//! and clear the flag by name.
use x4::Address;
use x4::patch::{CodePage, add_unwind, swap_block};

use super::c_api;
use super::trampoline_bytes::{patched_bytes, trampoline, x4_at};
use super::types::{JUMP, ORIGINAL, PAGE, PATCH, PILOT_SLOTS, SITES, TRAMP};

/// The page search's anchor: the first site (C's 0xd93052).
const ANCHOR_RVA: u32 = 0xd9_3052;
/// The page search stops before this distance.
const SEARCH_SPAN: usize = 0x7000_0000;
/// A page closer than this to the end of a rel32's reach is refused.
const REACH_MARGIN: i64 = 0x1_0000;

/// Site `site`'s trampoline on the page (C's pview_tramp: page + site * 0x40, whatever the page).
pub fn trampoline_at(site: usize) -> Address {
    Address::new(c_api::page() as usize).offset(site * TRAMP)
}

/// `expected` swapped for `value` at the 9.00 RVA `rva` of the image the module patches, in one 16-byte
/// compare-and-swap of the aligned block holding them (C's pview_cas; x4::patch::swap_block is it).
pub fn swap(rva: u32, expected: &[u8], value: &[u8]) -> bool {
    swap_block(c_api::base(), rva, expected, value)
}

/// X4's bytes of site `site` as the running build has them (PVIEW_ORIGINAL), `length` of them.
fn original(site: usize) -> [u8; ORIGINAL] {
    let mut bytes = [0u8; ORIGINAL];
    c_api::site_original(site, &mut bytes);
    bytes
}

/// The image holds `bytes` at site `site` (C's plain memcmp).
fn site_holds(site: usize, bytes: &[u8]) -> bool {
    x4::c::slice(x4_at(c_api::site_rva(site)).as_c().cast_const(), bytes.len()) == bytes
}

/// Every site reaches a page at `page` by a rel32, with a margin to spare.
fn reachable(page: *mut u8) -> bool {
    (0..SITES).all(|i| {
        let distance = (page as i64).wrapping_sub(x4_at(c_api::site_rva(i)).value() as i64 + PATCH as i64);
        distance > i64::from(i32::MIN) + REACH_MARGIN && distance < i64::from(i32::MAX) - REACH_MARGIN
    })
}

/// A fresh read-write page every site reaches, searched outward from the first site in 64 KiB steps; null when
/// none.
pub(super) fn alloc_page() -> *mut u8 {
    CodePage::<PAGE>::near_in(c_api::base(), ANCHOR_RVA, SEARCH_SPAN, |page| reachable(page.as_c()))
        .map_or(core::ptr::null_mut(), CodePage::as_c)
}

/// The jump sites' trampolines call their stub in X4's function's own frame (rsp as at the site): their unwind
/// entries. The call sites' trampolines only jump.
pub fn add_unwinds() -> bool {
    (0..SITES).all(|i| {
        c_api::site_kind(i) != JUMP
            || add_unwind(
                c_api::base(),
                c"pilot_stock_view",
                trampoline_at(i),
                TRAMP as u32,
                c_api::site_rva(i),
                &[],
            )
    })
}

/// Every slot's view cleared.
fn clear_views() {
    for slot in 0..PILOT_SLOTS as u32 {
        c_api::view_state_set(slot, 0);
    }
}

/// At the stop: X4's bytes back, last site first; a site already original is left alone. Without a page there is
/// nothing to restore (true). The flag and the views are cleared only when every site came back.
pub fn uninstall() -> bool {
    let mut ok = true;
    for i in (0..SITES).rev() {
        if c_api::page().is_null() {
            break;
        }
        let patched = patched_bytes(i, trampoline_at(i));
        let x4_bytes = original(i);
        if site_holds(i, &x4_bytes[..PATCH]) {
            continue;
        }
        if !swap(c_api::site_rva(i), &patched, &x4_bytes[..PATCH]) {
            ok = false;
        }
    }
    if ok {
        c_api::installed_set(false);
        clear_views();
    }
    ok
}

/// The first pass (frame thread): sites as X4 has them, the page (made once), the trampolines, their unwind entries,
/// the views cleared, then each site by one compare-and-swap; a refused swap restores what was patched.
pub fn install() -> bool {
    if c_api::installed() {
        return true;
    }
    for i in 0..SITES {
        if !site_holds(i, &original(i)[..c_api::site_length(i)]) {
            return false;
        }
    }
    if c_api::page().is_null() {
        c_api::page_set(alloc_page());
    }
    let Some(page) = CodePage::<PAGE>::from_c(c_api::page()) else {
        return false;
    };
    if !page.write(|w| (0..SITES).all(|i| w.copy((i * TRAMP) as u32, &trampoline(i)))) {
        return false;
    }
    if !add_unwinds() {
        return false;
    }
    clear_views();
    c_api::installed_set(true);
    for i in 0..SITES {
        let patched = patched_bytes(i, trampoline_at(i));
        if !swap(c_api::site_rva(i), &original(i)[..PATCH], &patched) {
            uninstall();
            c_api::installed_set(false);
            return false;
        }
    }
    true
}

/// Every later pass: each site and each trampoline byte for byte as written.
pub fn intact() -> bool {
    if !c_api::installed() || c_api::page().is_null() {
        return false;
    }
    (0..SITES).all(|i| {
        let at = trampoline_at(i);
        site_holds(i, &patched_bytes(i, at)) && x4::c::slice(at.as_c().cast_const(), TRAMP) == trampoline(i)
    })
}
