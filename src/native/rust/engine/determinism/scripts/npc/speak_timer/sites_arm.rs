//! The arm: on the UI thread before the first step, the pins checked and both sites swapped to ours (both or
//! neither); a loading-UI reload finds it armed and answers again.
use x4::{CText, gate, os};

use super::pins_verify::pins_verify;
use super::sites_read::{lipsync_read, timer_read};
use super::sites_write::{site_write, timer_write};
use super::state::STATE;
use super::types::{LIPSYNC_ORIGINAL, LIPSYNC_PATCHED, LIPSYNC_SITE, TIMER_ORIGINAL, TIMER_PATCHED};

/// The old fixed-tick mod's DLL, whose patches ours must not meet (C's L"x4lan_fixedtick_64.dll").
const FIXED_TICK_DLL: &core::ffi::CStr = c"x4lan_fixedtick_64.dll";

/// Records where the arm stopped and answers false.
fn refuse(stage: &'static core::ffi::CStr) -> bool {
    STATE.stage.set(CText::of(stage));
    false
}

/// Arms both sites once (C's speak_timer_arm): refused without a session, while a snapshot's boot runs, after
/// tick 0, off the UI thread, beside the fixed-tick DLL, on unpinned code or a site holding other bytes.
pub fn arm() -> bool {
    if STATE.installed.get() != 0 {
        // Identical rerun after a loading-UI reload.
        return gate::active();
    }
    if !gate::active()
        || (gate::boot_mode() != 0 && gate::boot_phase() != 0)
        || gate::tick() != 0
        || !gate::on_frame_thread()
    {
        return false;
    }
    if os::module_loaded_c(FIXED_TICK_DLL) {
        return refuse(c"foreign_module");
    }
    if !pins_verify() {
        return refuse(c"pins");
    }
    if timer_read() != TIMER_ORIGINAL {
        return refuse(c"site");
    }
    if lipsync_read() != LIPSYNC_ORIGINAL {
        return refuse(c"lipsync_site");
    }
    if !timer_write(TIMER_ORIGINAL, TIMER_PATCHED) {
        return refuse(c"cas");
    }
    if !site_write(LIPSYNC_SITE, LIPSYNC_ORIGINAL, LIPSYNC_PATCHED) {
        timer_write(TIMER_PATCHED, TIMER_ORIGINAL);
        return refuse(c"lipsync_cas");
    }
    STATE.lipsync_patched.set(1);
    STATE.patched.set(1);
    STATE.restored.set(0);
    STATE.installed.set(1);
    STATE.stage.set(CText::of(c"armed"));
    true
}
