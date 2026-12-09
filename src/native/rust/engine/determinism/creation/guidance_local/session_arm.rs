//! The arm: right after the runtime IDs' local lists, before the load (UI thread).
use x4::{CText, Ordering};

use super::c_api;
use super::pins_verify::pins_verify;
use super::state::STATE;

/// Arm the rules (C's glocal_arm); a rerun after a loading-UI reload answers whether they are on.
pub fn arm() -> bool {
    if STATE.armed.get() != 0 {
        return STATE.on.load(Ordering::SeqCst) != 0;
    }
    if c_api::stats_active() == 0
        || c_api::rid_mode() != c_api::RUNTIME_IDS_SET
        || c_api::rid_sealed() != 0
        || x4::os::thread_id() != c_api::ui_thread()
    {
        STATE.stage.set(CText::of(c"guidance_phase"));
        return false;
    }
    if c_api::rid_local_on() == 0 {
        STATE.stage.set(CText::of(c"guidance_lists"));
        return false;
    }
    if c_api::script_rng_armed() == 0
        || c_api::script_rng_mask() & c_api::FRAME_KIND_MD == 0
        || c_api::script_rng_cue_installed() == 0
        || c_api::md_timed_armed() == 0
        || c_api::md_timed_sites_installed() != c_api::MD_TIMED_SITE_COUNT
    {
        STATE.stage.set(CText::of(c"guidance_frames"));
        return false;
    }
    if !pins_verify() {
        STATE.stage.set(CText::of(c"guidance_pins"));
        return false;
    }
    STATE.armed.set(1);
    STATE.stage.set(CText::of(c"armed"));
    STATE.on.swap(1, Ordering::SeqCst);
    true
}
