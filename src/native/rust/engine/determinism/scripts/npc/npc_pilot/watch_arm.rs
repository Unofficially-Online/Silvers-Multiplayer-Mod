//! Arming the watch before the load, emptying the rows, and counting a failure (C's npc_pilot_configure,
//! npc_pilot_clear, npc_pilot_failure).
use core::sync::atomic::Ordering;

use x4::os;

use super::c_api;
use super::state::STATE;
use super::types::{OPTION_NPC_DIAG, SAVED};

/// Watch the pilot `saved` (only SAVED) in a session that has not started, with the NPC diagnostics,
/// provenance, world identity and both interrupt hooks on: true when watched (C's npc_pilot_configure).
pub fn configure(saved: u64) -> bool {
    let ok = saved == SAVED
        && c_api::boot_mode() != 0
        && c_api::stats_active() != 0
        && os::thread_id() == c_api::ui_thread()
        && c_api::boot_options() & OPTION_NPC_DIAG != 0
        && c_api::provenance_enabled() != 0
        && c_api::world_identity_installed() != 0
        && c_api::interrupt_installed() != 0
        && c_api::interrupt_event_installed() != 0;
    if !ok {
        return false;
    }
    if STATE.enabled.get() != 0 {
        // The same immutable watch survives a UI reload.
        return c_api::origin_ready() != 0;
    }
    if c_api::boot_phase() != 0 || c_api::stats_issued() != 0 || STATE.calls.load(Ordering::SeqCst) != 0 {
        return false;
    }
    if c_api::origin_ready() == 0 && c_api::origin_prepare() == 0 {
        return false;
    }
    STATE.enabled.set(1);
    true
}

/// The row count to 0 on the UI thread outside any run (C's npc_pilot_clear).
pub fn clear() -> bool {
    if os::thread_id() != c_api::ui_thread()
        || !c_api::pilot_current().is_null()
        || c_api::overflow_depth() != 0
    {
        return false;
    }
    STATE.count.set(0);
    true
}

/// One failure, also counted as the interrupt hooks' (C's npc_pilot_failure).
pub fn failure() {
    STATE.failures.fetch_add(1, Ordering::SeqCst);
    c_api::interrupt_failure_bump();
}
