//! The arming (C's eco_arm): before the snapshot load, on the UI thread (the MoveWorker); a rerun is accepted.
use x4::{CText, gate};

use super::c_api;
use super::state::STATE;
use super::types::SITE_ORIGINAL;

/// gate.economy_load_rng(): true when armed (now or already).
pub fn arm() -> bool {
    if STATE.installed.get() != 0 {
        return gate::active();
    }
    if !gate::active()
        || gate::boot_mode() == 0
        || gate::boot_phase() != 0
        || gate::tick() != 0
        || !gate::on_frame_thread()
        || !c_api::world_identities()
    {
        return false;
    }
    if c_api::site_state() != SITE_ORIGINAL || !c_api::pins() {
        STATE.stage.set(CText::of(c"pins"));
        return false;
    }
    if STATE.page.get().is_null() {
        STATE.page.set(c_api::alloc_page());
    }
    if STATE.page.get().is_null() || !c_api::page_write() {
        STATE.stage.set(CText::of(c"page"));
        return false;
    }
    STATE.restored.set(0);
    if !c_api::swap(true) {
        STATE.stage.set(CText::of(c"cas"));
        return false;
    }
    STATE.installed.set(1);
    STATE.stage.set(CText::of(c"armed"));
    true
}
