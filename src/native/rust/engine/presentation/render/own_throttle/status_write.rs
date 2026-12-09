//! The OWN_THROTTLE_STATUS row, written as C's status calls wrote it.
use x4::Row;

use super::c_api;
use super::clock_read::tick_dt;
use super::fits_compute::ready;
use super::state::STATE;
use super::types::{ABSTAIN_NAMES, CHANNEL_NAMES, CHANNELS, FIT_NAMES, FITS};

/// The row (othr_status; its caller answers status_end).
pub fn status(row: &mut Row) {
    let a = &STATE.arming;
    let c = &STATE.counts;
    let m = &STATE.model;
    row.int("armed", a.armed.raw());
    row.ctext("why", a.why.get());
    row.uint("slot", a.slot.get());
    row.uint("rows", a.rows.get());
    row.int("motion", a.motion.raw());
    row.u64("calls", c.calls.get());
    row.u64("adjusted", c.adjusted.get());
    row.u64("outside", c.outside.get());
    row.u64("stale", c.stale.get());
    row.u64("frames", c.frames.get());
    row.u64("partial", c.partial.get());
    row.uint("grace", m.grace_ticks.get());
    row.uint("lag", m.lag_max_ticks.get());
    row.general("dt", tick_dt(), 4);
    row.key("response");
    row.append_u64(STATE.shown.resp_opened.get()).append_text("/").append_u64(STATE.shown.resp_led.get());
    let fits = m.fits.get();
    let mut i = 0;
    while row.fits() && i < FITS {
        let f = &fits[i];
        row.key(FIT_NAMES[i]);
        row.append_u64(f.samples).append_text("/").append_int(i32::from(ready(f)));
        row.append_text("/").append_general(f.err, 3).append_text("/").append_general(f.base, 3);
        i += 1;
    }
    let mut ch = 0;
    while row.fits() && ch < CHANNELS {
        row.key(CHANNEL_NAMES[ch]);
        row.append_u64(c.confirmed.at(ch)).append_text("/").append_u64(c.refused.at(ch));
        row.append_text("/").append_u64(c.unseen.at(ch));
        ch += 1;
    }
    row.key("abstain");
    let mut cause = 0;
    while row.fits() && cause < ABSTAIN_NAMES.len() {
        row.append_text(if cause != 0 { "," } else { "" });
        row.append_text(ABSTAIN_NAMES[cause]).append_text(":").append_u64(c.abstains.at(cause));
        cause += 1;
    }
    smooth_write(row);
    hook_write(row);
}

/// The fields smooth= to slope= (othr_status_smooth).
fn smooth_write(row: &mut Row) {
    let m = &STATE.model;
    let c = &STATE.counts;
    row.key("smooth");
    row.append_u64(m.smooth_samples.get()).append_text("/").append_general(m.smooth_err.get(), 3);
    row.key("order");
    row.append_u64(m.order.at(0)).append_text("/").append_u64(m.order.at(1));
    row.key("motion");
    row.append_u64(c.motion_paths.get()).append_text("/").append_u64(c.motion_refused.get());
    row.append_text("/").append_general(m.motion_err.get(), 3).append_text("/");
    row.append_u64(m.motion_samples.get());
    row.key("motion_why");
    for i in 0..c.motion_why.get().len() {
        if i != 0 {
            row.append_text(",");
        }
        row.append_u64(c.motion_why.at(i));
    }
    row.key("slope");
    for i in 0..4 {
        if i != 0 {
            row.append_text(",");
        }
        row.append_general(m.slope.at(i), 4);
    }
}

/// The field hook= from the hook kept in C (othr_status_hook).
fn hook_write(row: &mut Row) {
    row.key("hook");
    row.append_int(c_api::hooked()).append_text("/").append_int(c_api::hook_restored());
    row.append_text("/").append_u64(c_api::hook_calls()).append_text("/").append_u64(c_api::hook_short());
    row.append_text("/").append_u64(c_api::hook_thread());
}
