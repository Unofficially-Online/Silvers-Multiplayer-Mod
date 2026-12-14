//! The trampoline page: found near X4's rule so that every call reaches it, then written with the two
//! trampolines to our rules (C: dks_alloc_page, dks_write_trampoline and the page part of dks_install).
use x4::hook::Code;
use x4::patch::{CodePage, alloc_near};

use super::c_api;
use super::call_bytes::call_at;
use super::state::STATE;
use super::types::{CALL_BYTES, PAGE, REACH_MARGIN, SITES, TRAMP, TRAMP_FILL};

/// Every call reaches a page at `page` with the margin to spare.
fn page_fits(page: *mut u8) -> bool {
    (0..SITES).all(|i| {
        let distance = (page as i64).wrapping_sub(call_at(i).value() as i64 + CALL_BYTES as i64);
        distance > i64::from(i32::MIN) + REACH_MARGIN && distance < i64::from(i32::MAX) - REACH_MARGIN
    })
}

/// A fresh read-write page every call reaches, searched outward from X4's rule; NULL when none.
fn alloc_page() -> *mut u8 {
    alloc_near(c_api::may_address().as_c(), PAGE, page_fits)
}

/// The page (made on first use): int3, the trampolines to the rule and to the pad searches' rule, in one write
/// session (read-write, bytes, execute-read, flush); false: no page or a refused protection change.
pub fn fill() -> bool {
    if STATE.page.get().is_none() {
        STATE.page.set(CodePage::from_c(alloc_page()));
    }
    let Some(page) = STATE.page.get() else {
        return false;
    };
    let any = Code::of::<c_api::RuleFn>(c_api::c_functions::dks_rule_any);
    let pick = Code::of::<c_api::RuleFn>(c_api::c_functions::dks_rule_pick);
    page.write(|w| w.fill_int3(0, TRAMP_FILL) && w.jump(0, any) && w.jump(TRAMP as u32, pick))
}
