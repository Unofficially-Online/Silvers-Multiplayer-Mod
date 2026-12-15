//! The arming (C's erng_arm): before the first admitted frame, on the UI thread; needs the
//! world identities.
use x4::{CText, Ordering, gate};

use super::c_api;
use super::state::STATE;
use super::types::SITE_ORIGINAL;

/// gate.engine_refresh_rng(): true when armed (now or already).
pub fn arm() -> bool {
    if STATE.installed.get() != 0 {
        return gate::active();
    }
    if !gate::active()
        || gate::boot_mode() == 0
        || gate::boot_phase() != 0
        || gate::tick() != 0
        || !gate::on_frame_thread()
    {
        return false;
    }
    if !c_api::world_identity_installed() {
        STATE.stage.set(CText::of(c"needs"));
        return false;
    }
    if !c_api::pins() || c_api::site_state() != SITE_ORIGINAL {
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
    for counter in [&STATE.keyed, &STATE.native, &STATE.unmapped, &STATE.fallback, &STATE.load] {
        counter.set(0);
    }
    STATE.failures.store(0, Ordering::SeqCst);
    STATE.restored.set(0);
    if !c_api::swap(true) {
        STATE.stage.set(CText::of(c"cas"));
        return false;
    }
    STATE.done.set(1);
    STATE.installed.set(1);
    STATE.stage.set(CText::of(c"armed"));
    c_api::attach_arm();
    true
}
