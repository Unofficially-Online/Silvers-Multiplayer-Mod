//! The stop: X4's two jumps back (body first, then the tests, each only while ours), the mode off.
use super::c_api;
use super::state::STATE;
use super::types::{PATCHED_BODY, PATCHED_TESTS};

/// X4's bytes back at each site still ours; the deep scan off (C: scm_scan_off).
pub fn scan_off() {
    if STATE.patched.get() & PATCHED_BODY != 0 && c_api::body_site_restore() {
        STATE.patched.set(STATE.patched.get() & !PATCHED_BODY);
    }
    if STATE.patched.get() & PATCHED_TESTS != 0 && c_api::tests_site_restore() {
        STATE.patched.set(STATE.patched.get() & !PATCHED_TESTS);
    }
    c_api::set_scan_on(0);
}

/// At the stop: the sites back, the mode unarmed, no ship per slot (C: scm_stop).
pub fn stop() {
    c_api::level_restore_c();
    c_api::hud_uninstall_c();
    scan_off();
    c_api::set_armed(0);
    c_api::ships_clear();
}
