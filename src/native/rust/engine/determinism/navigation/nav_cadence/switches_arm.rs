//! The switches, armed on the UI thread before the first frame: the cadence (gate.nav_cadence), then the probe and
//! parameter deadline inits (gate.nav_probe_init, gate.nav_params_init).
use x4::CText;
use x4::{Ordering, gate, os};

use super::c_api;
use super::pins_verify::{FIXED_TICK_DLL, verify_pins};
use super::sites_install::install_sites;
use super::sites_read::sites_are;
use super::state::{Deadlines, STATE};
use super::types::{ACTOR_CAPACITY, Counts, WATCH, mode};

/// A session before its first admitted frame, on the UI thread (C's `!stats.active || (boot_mode && boot_phase)
/// || stats.issued || GetCurrentThreadId() != ui_thread`, negated).
fn before_first_frame() -> bool {
    gate::active()
        && !(gate::boot_mode() != 0 && gate::boot_phase() != 0)
        && gate::tick() == 0
        && gate::on_frame_thread()
}

/// The stage of a refused arm.
fn refuse(stage: &'static core::ffi::CStr) -> bool {
    STATE.stage.set(CText::of(stage));
    false
}

/// The counts, the rows' seen marks and the row count back to zero for a new arm.
fn reset_counts() {
    STATE.frame.set([Counts::ZERO; 2]);
    STATE.total.set([Counts::ZERO; 2]);
    STATE.tick.set(u64::MAX);
    STATE.first_now.set(0);
    STATE.first_mid.set(0);
    STATE.unreadable.set(0);
    STATE.restored.set(0);
    STATE.rows.seen.set([0; ACTOR_CAPACITY]);
    STATE.rows.watch_seen.set([0; WATCH]);
    STATE.rows.count.store(0, Ordering::Relaxed);
}

/// Arms `armed_mode` (far, every or observe) before the first frame; an identical rerun after a loading-UI reload
/// answers the first arm (C's nav_cadence_arm).
pub fn arm(armed_mode: i32) -> bool {
    if STATE.installed.get() != 0 {
        return gate::active() && armed_mode == STATE.mode.get();
    }
    let known = armed_mode == mode::FAR || armed_mode == mode::EVERY || armed_mode == mode::OBSERVE;
    if !known || !before_first_frame() {
        return false;
    }
    if !c_api::nav_entry_owned() {
        return refuse(c"nav_module");
    }
    if os::module_loaded(&FIXED_TICK_DLL) {
        return refuse(c"foreign_module");
    }
    if !verify_pins() {
        return refuse(c"pins");
    }
    if !sites_are(mode::OBSERVE) {
        return refuse(c"site");
    }
    reset_counts();
    if armed_mode != mode::OBSERVE {
        if !install_sites(armed_mode) {
            return refuse(c"cas");
        }
        STATE.patched.set(1);
    }
    STATE.mode.set(armed_mode);
    STATE.installed.set(1);
    STATE.stage.set(CText::of(c"armed"));
    STATE.active.swap(1, Ordering::SeqCst);
    true
}

/// One kind of deadline init armed after the cadence (C's nav_probe_arm / nav_params_arm): its table and counts
/// cleared once; a rerun answers whether the cadence is installed.
fn arm_deadlines(d: &Deadlines) -> bool {
    if d.armed.get() != 0 {
        return STATE.installed.get() != 0;
    }
    if STATE.installed.get() == 0 || !before_first_frame() {
        return false;
    }
    d.table.with_mut(|table| table.fill(0));
    d.count.set(0);
    d.pins.set(0);
    d.inits.set(0);
    d.unmapped.set(0);
    d.created.set(0);
    d.first.set(0);
    d.frame_pins.set(0);
    d.frame_inits.set(0);
    d.tick.set(u64::MAX);
    d.armed.set(1);
    true
}

/// The obstacle-probe deadline init (C's nav_probe_arm).
pub fn arm_probe() -> bool {
    arm_deadlines(&STATE.probe)
}

/// The parameter deadline init (C's nav_params_arm).
pub fn arm_params() -> bool {
    arm_deadlines(&STATE.params)
}
