//! The nine calls switched to our trampolines and back, one compare-and-swap each, and the tick check
//! (C: dks_install, dks_uninstall, dks_check).
use x4::CText;

use super::c_api;
use super::call_bytes::{call_at, original, ours};
use super::page_write::fill;
use super::state::STATE;
use super::types::{CALL_BYTES, SITES};

/// The trampolines and every call to them; a refused call puts the earlier ones back. False refused (why set).
pub fn install() -> bool {
    if STATE.installed.get() != 0 {
        return true;
    }
    if !fill() {
        STATE.why.set(CText::of(c"page"));
        return false;
    }
    STATE.installed.set(1);
    for i in 0..SITES {
        let ours = ours(i);
        STATE.patched.set_at(i, ours);
        if !c_api::swap_bytes(c_api::site_rva(i), &original(i), &ours) {
            for j in 0..i {
                c_api::swap_bytes(c_api::site_rva(j), &STATE.patched.at(j), &original(j));
            }
            STATE.installed.set(0);
            STATE.why.set(CText::of(c"site"));
            return false;
        }
    }
    true
}

/// At the stop: the rules answer X4's from here on, then every call back to X4's ("restore" on a failure).
pub fn uninstall() {
    if STATE.installed.get() == 0 {
        return;
    }
    STATE.installed.set(0);
    for i in 0..SITES {
        if !c_api::swap_bytes(c_api::site_rva(i), &STATE.patched.at(i), &original(i)) {
            STATE.why.set(CText::of(c"restore"));
        }
    }
}

/// Every gate tick: every call still ours; false (check "site_lost" once) on any other bytes.
pub fn check() -> bool {
    if STATE.installed.get() == 0 {
        return true;
    }
    for i in 0..SITES {
        let mut now = [0u8; CALL_BYTES];
        if !call_at(i).read_into(&mut now) || now != STATE.patched.at(i) {
            if STATE.check_why.get().is(c"-") {
                STATE.check_why.set(CText::of(c"site_lost"));
            }
            return false;
        }
    }
    true
}
