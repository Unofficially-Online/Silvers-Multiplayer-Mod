//! Arming (UI thread, before the first admitted frame), the watch's arming, the per-tick check and the restore.
//! The pins, the page, the sites' states and their switches are the kept C part (c_kept.h), reached through
//! c_api imports.
use x4::float::{floor, to_u64_c};
use x4::{Ordering, gate, os};

use super::c_api;
use super::rows_write::flush;
use super::state::{STATE, stage};
use super::types::{Mode, RATE, RATE_MAX};

/// The largest tick a watch window may end at.
const WINDOW_MAX: f64 = 1e9;

/// A rate gate.nav_search accepts: 0 (the built-in rate) or a whole number of steps from 1 to RATE_MAX.
fn rate_ok(rate: f64) -> bool {
    rate == 0.0 || (rate.is_finite() && floor(rate) == rate && rate >= 1.0 && rate <= RATE_MAX as f64)
}

/// The rate to keep for `rate` (0: the built-in one).
fn rate_of(rate: f64) -> u64 {
    if rate == 0.0 { RATE } else { to_u64_c(rate) }
}

/// The arm may read X4's state: a session runs, no frame admitted yet, no snapshot load past its start, on the UI
/// thread.
fn arm_time() -> bool {
    gate::active()
        && gate::tick() == 0
        && !(gate::boot_mode() != 0 && gate::boot_phase() != 0)
        && os::thread_id() == gate::frame_thread()
}

/// gate.nav_search(mode, rate): 'steps' or 'observe' (`name` up to its first 0); the setup's repeat answers
/// whether the same is armed. True when armed.
pub fn arm(name: Option<&[u8]>, rate: f64) -> bool {
    let mode = Mode::of_name(name);
    if mode == Mode::OFF {
        stage(c"mode");
        return false;
    }
    if !rate_ok(rate) {
        stage(c"rate");
        return false;
    }
    if STATE.installed.get() != 0 {
        return STATE.mode.get() == mode.value() && STATE.rate.get() == rate_of(rate) && c_api::owned() != 0;
    }
    if !arm_time() {
        stage(c"state");
        return false;
    }
    if c_api::pins() == 0 {
        stage(c"pins");
        return false;
    }
    if c_api::start_site_state() != 0 || c_api::step_site_state() != 0 || c_api::entry_state() != 0 {
        stage(c"site");
        return false;
    }
    let mut seconds = 0.0f64;
    if c_api::tick_seconds_read(&mut seconds) == 0 || !seconds.is_finite() || seconds <= 0.0 {
        stage(c"tick_seconds");
        return false;
    }
    STATE.tick_seconds.set(seconds);
    STATE.qpc_hz.set(os::performance_frequency());
    c_api::page_alloc();
    if c_api::page_write() == 0 {
        stage(c"page");
        return false;
    }
    STATE.rate.set(rate_of(rate));
    STATE.mode.set(mode.value());
    for counter in [
        &STATE.searches,
        &STATE.steps,
        &STATE.stops,
        &STATE.timeouts,
        &STATE.max_steps,
        &STATE.max_free,
        &STATE.failures,
        &STATE.calls_seen,
    ] {
        counter.store(0, Ordering::SeqCst);
    }
    STATE.restored.set(0);
    STATE.any.swap(1, Ordering::SeqCst);
    if c_api::switch_sites(1) == 0 {
        STATE.any.swap(0, Ordering::SeqCst);
        STATE.mode.set(Mode::OFF.value());
        stage(c"busy");
        return false;
    }
    STATE.installed.set(1);
    stage(c"armed");
    true
}

/// gate.nav_search_watch(from, to): NAV_SEARCH rows for ticks from..to through the entry's watch (after the arm);
/// the repeat answers whether the same window is armed.
pub fn watch_arm(from: f64, to: f64) -> bool {
    if !from.is_finite()
        || !to.is_finite()
        || floor(from) != from
        || floor(to) != to
        || from < 1.0
        || to < from
        || to > WINDOW_MAX
    {
        stage(c"window");
        return false;
    }
    if STATE.to.get() != 0 {
        return to_u64_c(from) == STATE.from.get() && to_u64_c(to) == STATE.to.get() && c_api::owned() != 0;
    }
    if STATE.installed.get() == 0 || gate::tick() != 0 || os::thread_id() != gate::frame_thread() {
        stage(c"watch_state");
        return false;
    }
    STATE.wrapped.set(1); // before the switch: the view hides the entry from the first byte written
    if c_api::switch_entry(1) == 0 {
        STATE.wrapped.set(0);
        stage(c"entry_busy");
        return false;
    }
    STATE.rows.store(0, Ordering::SeqCst);
    STATE.dropped.store(0, Ordering::SeqCst);
    STATE.from.set(to_u64_c(from));
    STATE.to.set(to_u64_c(to));
    true
}

/// Every gate tick: the rows flushed; false once a site changed (then the gate stops with STOP_REASON).
pub fn check() -> bool {
    flush();
    if STATE.failures.load(Ordering::SeqCst) != 0 {
        return false;
    }
    if c_api::owned() == 0 {
        stage(c"site_changed");
        STATE.failures.fetch_add(1, Ordering::SeqCst);
        return false;
    }
    true
}

/// At the stop: the entry, then both sites given back; a site not ours (or busy) stays and the stage says so.
pub fn restore() {
    if STATE.installed.get() == 0 {
        return;
    }
    if STATE.wrapped.get() != 0 {
        if c_api::entry_state() != 1 {
            stage(c"restore_foreign");
            return;
        }
        if c_api::switch_entry(0) == 0 {
            stage(c"restore_busy");
            return;
        }
        STATE.wrapped.set(0);
    }
    if c_api::start_site_state() != 1 || c_api::step_site_state() != 1 {
        stage(c"restore_foreign");
        return;
    }
    if c_api::switch_sites(0) == 0 {
        stage(c"restore_busy");
        return;
    }
    STATE.installed.set(0);
    STATE.restored.set(1);
    stage(c"restored");
    flush();
    STATE.any.swap(0, Ordering::SeqCst);
    STATE.mode.set(Mode::OFF.value()); // a thread still inside a step answers X4's clock from now on
}
