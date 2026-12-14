//! The rule: a cancel from a menu-open call site answers from the conversation's owner; X4's own calls (any other
//! caller, another thread, a stopped session) run X4's code by the trampoline.
use x4::c::Opaque;
use x4::os;

use super::c_api;
use super::state::{STATE, bump};
use super::types::{CancelFn, RULE_KEPT, RULE_PASSED, RULE_REFUSED, SITES, TRAMPOLINE};

/// 1 a menu open that keeps another player's conversation, 0 refused (this client's own), -1 X4's own call
/// (cvc_rule; the return address's 9.00 RVA tells the call sites).
pub fn resolve_rule(ret_rva: usize) -> i32 {
    let mut site = false;
    for i in 0..SITES {
        site |= ret_rva == c_api::site_rva(i as u32) as usize;
    }
    if !site || c_api::session_active() == 0 || os::thread_id() != c_api::ui_thread() {
        return RULE_PASSED;
    }
    // C's `cvo_owner_now() ? cvo_owner_now() : 1u` asks the owner twice.
    let owner = if c_api::owner_now() != 0 { c_api::owner_now() } else { 1 };
    let own = if c_api::own_slot() != 0 { c_api::own_slot() } else { 1 };
    i32::from(owner != own)
}

/// Kept and refused calls answer without X4's cancel; every other call runs X4's code (cvc_dispatch).
pub fn resolve_cancel(ret_rva: usize, manager: Opaque, force: u8) -> u8 {
    let rule = resolve_rule(ret_rva);
    if rule == RULE_KEPT {
        bump(&STATE.kept);
        return 1;
    }
    if rule == RULE_REFUSED {
        bump(&STATE.refused);
        return 0;
    }
    bump(&STATE.passed);
    let original = STATE.original_test.get().unwrap_or_else(trampoline);
    original(manager, force)
}

/// The page's trampoline as X4's cancel (C's cast of cvc_page + CVC_TRAMPOLINE; C calls it unchecked).
fn trampoline() -> CancelFn {
    STATE
        .page
        .get()
        .and_then(|page| page.address_at(TRAMPOLINE))
        .and_then(|at| at.as_c_fn::<CancelFn>())
        .expect("cvc_page")
}
