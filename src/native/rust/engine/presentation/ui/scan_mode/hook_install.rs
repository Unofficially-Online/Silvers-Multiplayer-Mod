//! Arming: the mode (pins, the stock slots and the UI replay's travel family) and, with the flight family, the deep
//! scan: X4's functions and the two jumps over X4's own per-frame progress.
use x4::{CText, gate};

use super::c_api::{self, Functions};
use super::hook_restore::scan_off;
use super::pins_verify::{pins, scan_pins};
use super::state::STATE;
use super::types::{PATCHED_BODY, PATCHED_TESTS};

/// The deep scan's part of the arming: without the flight family or its pins the mode alone is armed (C:
/// scm_scan_arm).
fn scan_arm() {
    STATE.scan_ticks.set(0);
    STATE.scan_finished.set(0);
    STATE.scan_aborted.set(0);
    STATE.scan_lost.set(0);
    if !c_api::flight_family() {
        STATE.scan_why.set(CText::of(c"needs_flight"));
        return;
    }
    if !scan_pins() {
        STATE.scan_why.set(CText::of(c"pins"));
        return;
    }
    STATE.functions.set(Functions::from_image());
    if c_api::tests_site_patch() {
        STATE.patched.set(STATE.patched.get() | PATCHED_TESTS);
    }
    if STATE.patched.get() & PATCHED_TESTS != 0 && c_api::body_site_patch() {
        STATE.patched.set(STATE.patched.get() | PATCHED_BODY);
    }
    if STATE.patched.get() != PATCHED_TESTS | PATCHED_BODY {
        scan_off();
        STATE.scan_why.set(CText::of(c"patch"));
        return;
    }
    c_api::set_scan_on(1);
    STATE.scan_why.set(CText::of(c"-"));
}

/// gate.scan_mode(1): after the stock slots and the UI replay, before the first tick; an identical re-arm after a
/// UI reload answers whether a session runs (C: scm_arm).
pub fn arm() -> bool {
    if c_api::armed() {
        return gate::active();
    }
    if !gate::active() || gate::tick() != 0 || !gate::on_frame_thread() {
        STATE.why.set(CText::of(c"late_or_thread"));
        return false;
    }
    if !c_api::stock_and_travel() {
        STATE.why.set(CText::of(c"needs_stock_and_travel"));
        return false;
    }
    if !pins() {
        STATE.why.set(CText::of(c"pins"));
        return false;
    }
    c_api::ships_clear();
    c_api::counters_clear();
    c_api::set_armed(1);
    STATE.why.set(CText::of(c"-"));
    scan_arm();
    super::hud_apply::arm();
    true
}
