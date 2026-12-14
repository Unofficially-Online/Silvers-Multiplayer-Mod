//! Arming after native_gate_nav_cadence, before the first admitted frame: the controller's slot 33 entry to our
//! hook by compare-and-swap (C: nav_player_arm).
use x4::Ordering;

use super::c_api;
use super::state::{STATE, stage};
use super::types::TICK_NONE;

/// The fixed-tick DLL whose presence refuses arming, as UTF-16 with its terminating 0.
const FIXED_TICK_DLL: [u16; 23] = wide(b"x4lan_fixedtick_64.dll\0");

/// An ASCII text as a UTF-16 one (the terminating 0 included in `text`).
const fn wide<const N: usize>(text: &[u8; N]) -> [u16; N] {
    let mut out = [0u16; N];
    let mut i = 0;
    while i < N {
        out[i] = text[i] as u16;
        i += 1;
    }
    out
}

/// Every counter back to zero for a new session.
fn counters_clear() {
    STATE.calls.store(0, Ordering::SeqCst);
    STATE.failures.store(0, Ordering::SeqCst);
    let counts = &STATE.counts;
    for counter in [
        &counts.admitted,
        &counts.manual,
        &counts.parked,
        &counts.scoped,
        &counts.unscoped,
        &counts.drawn,
        &counts.rows,
        &counts.unmapped,
    ] {
        counter.set(0);
    }
    STATE.frame_admitted.set(0);
}

/// Arm the hook; again (a loading-UI reload): whether the session and nav_cadence are on.
pub fn arm() -> bool {
    if STATE.installed.is_set() {
        return c_api::stats_active() != 0 && c_api::nav_cadence_installed() != 0;
    }
    if c_api::nav_cadence_installed() == 0
        || c_api::stats_active() == 0
        || (c_api::boot_mode() != 0 && c_api::boot_phase() != 0)
        || c_api::stats_issued() != 0
        || x4::os::thread_id() != c_api::ui_thread()
    {
        return false;
    }
    if x4::os::module_loaded(&FIXED_TICK_DLL) {
        stage(c"foreign_module");
        return false;
    }
    if c_api::pins() == 0 {
        stage(c"pins");
        return false;
    }
    if c_api::entry_to_hook() == 0 {
        stage(c"entry");
        return false;
    }
    counters_clear();
    STATE.tick.set(TICK_NONE);
    STATE.seen.set(false);
    STATE.installed.set(true);
    STATE.restored.set(false);
    stage(c"armed");
    true
}
