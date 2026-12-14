//! Our page (within a call's reach of every site) with one stub per site, and the sites' swaps: a 16-byte block
//! compare-and-swap (view_points' view_cas_bytes), or one protected write for a site across two blocks (only while
//! nothing runs there: the session's start and its stop).
use x4::Address;
use x4::data::event;
use x4::patch::{self, CodePage};

use super::c_api;
use super::sites_encode::{crossing, site_at, site_bytes, site_now, site_rva, site_size};
use super::sites_verify::stub_bytes;
use super::state::STATE;
use super::types::{CALL_BYTES, PAGE_BYTES, REACH_MARGIN, SITES, STUB_BYTES, STUBS_BYTES};

/// A page within a call's reach of every site, searched from the bomb question's 64 KiB boundary
/// (fnot_alloc_page).
pub fn alloc_page() -> Option<CodePage<PAGE_BYTES>> {
    CodePage::<PAGE_BYTES>::near(event::proposed::site::BOMB_ATTACHED_OWNER_QUESTION_1, |page| {
        let start = c_api::page_address(page);
        let mut reach = true;
        for i in 0..SITES {
            let d = c_api::distance(start, site_at(i).offset(CALL_BYTES as usize));
            if !(d > i64::from(i32::MIN) + REACH_MARGIN && d < i64::from(i32::MAX) - REACH_MARGIN) {
                reach = false;
            }
        }
        reach
    })
}

/// One stub per site: an absolute jump to its function, int3 after (fnot_write_stubs, in the page's session).
pub fn write_stubs(page: CodePage<PAGE_BYTES>) -> bool {
    page.write(|code| {
        let mut ok = code.fill_int3(0, STUBS_BYTES as u32);
        for i in 0..SITES {
            ok = ok && code.copy(STUB_BYTES * i, &stub_bytes(i));
        }
        ok
    })
}

/// Site i across two blocks: X4's code compared (plain), then one protected write (fnot_write_whole).
fn write_whole(i: u32, expected: &[u8], value: &[u8]) -> bool {
    if site_now(i)[..expected.len()] != *expected {
        return false;
    }
    patch::write_code(site_at(i), value)
}

/// Site i from X4's bytes to ours (`ours`) or back (fnot_site_swap).
fn site_swap(i: u32, ours: bool) -> bool {
    let from = site_bytes(i, !ours);
    let to = site_bytes(i, ours);
    let n = site_size(i) as usize;
    if crossing(i) {
        write_whole(i, &from[..n], &to[..n])
    } else {
        c_api::view_cas(site_rva(i), &from[..n], &to[..n])
    }
}

/// The posts first (reached only through a question's yes), then the questions; one fails: none (fnot_swap).
pub fn swap(ours: bool) -> bool {
    if ours {
        let mut done = 0;
        while done < SITES {
            if !site_swap(SITES - 1 - done, true) {
                break;
            }
            done += 1;
        }
        if done == SITES {
            return true;
        }
        while done > 0 {
            done -= 1;
            let _ = site_swap(SITES - 1 - done, false);
        }
        return false;
    }
    let mut ok = true;
    for i in 0..SITES {
        if !site_swap(i, false) {
            ok = false;
        }
    }
    ok
}

/// Our page, allocated at the first arming (C's `if (!fnot_page) fnot_page = fnot_alloc_page()`).
pub fn page() -> Option<CodePage<PAGE_BYTES>> {
    if STATE.page.get().is_null() {
        STATE.page.set(alloc_page().map_or(Address::NULL, c_api::page_address));
    }
    c_api::code_page()
}
