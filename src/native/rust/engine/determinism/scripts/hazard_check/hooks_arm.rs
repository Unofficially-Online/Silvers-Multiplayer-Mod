//! Arming: the Move wrappers go into the player timer before the first admitted frame (C: hzc_reset, hzc_arm).
use x4::{CText, Ordering};

use super::c_api;
use super::pins_verify::pins;
use super::state::STATE;
use super::types::INDEXES;

/// Every counter, the per-place tables, the last write and the failures back to zero.
pub fn reset() {
    let counters = &STATE.counters;
    for counter in [
        &counters.calls,
        &counters.admitted,
        &counters.blocked,
        &counters.checks,
        &counters.warnings,
        &counters.clicks,
        &counters.held,
        &counters.unreadable,
        &counters.last_check,
        &counters.set,
    ] {
        counter.set(0);
    }
    STATE.by_index.checks.set([0; INDEXES]);
    STATE.by_index.clicks.set([0; INDEXES]);
    STATE.by_index.tick.set([0; INDEXES]);
    STATE.written.wrote.set(false);
    STATE.failures.store(0, Ordering::Relaxed);
}

/// Install the wrappers: on the UI thread, in a session, before the first admitted frame, after the player
/// timer, with every pin holding. An identical rerun after a loading-UI reload answers whether it still holds.
pub fn arm() -> bool {
    if STATE.installed.is_set() {
        return c_api::stats_active() != 0 && c_api::pt_installed() != 0;
    }
    if c_api::stats_active() == 0
        || (c_api::boot_mode() != 0 && c_api::boot_phase() != 0)
        || c_api::stats_issued() != 0
        || x4::os::thread_id() != c_api::ui_thread()
    {
        return false;
    }
    if c_api::pt_installed() == 0 {
        STATE.stage.set(CText::of(c"timer"));
        return false;
    }
    if !pins() {
        STATE.stage.set(CText::of(c"pins"));
        return false;
    }
    reset();
    c_api::pt_hazard_install();
    STATE.installed.set(true);
    STATE.restored.set(false);
    STATE.stage.set(CText::of(c"armed"));
    true
}
