//! Render-shot status, followed in the shared Lua binding by the ahead fields.
use x4::Row;

use super::c_api;
use super::state::{STATE, Timing};
use super::types::{LEAD, MOTION, PROBE};

/// Keep mode, sample and draw counters in the order used by the stop row.
fn counters(row: &mut Row) {
    let mode = match c_api::mode() {
        LEAD => "lead",
        MOTION => "motion",
        PROBE => "probe",
        _ => "off",
    };
    row.text("mode", mode);
    row.int("armed", c_api::armed());
    row.int("active", c_api::active());
    row.ctext("stage", c_api::stage());
    row.ctext("why", c_api::why());
    row.u64("noted", c_api::noted());
    row.u64("notes_capped", c_api::notes_capped());
    row.u64("samples", c_api::samples());
    row.u64("sample_skip", c_api::sample_skip());
    row.uint("items", if c_api::valid() != 0 { c_api::current_count() } else { 0 });
    row.u64("items_max", c_api::items_max());
    row.u64("capped", c_api::capped());
    row.u64("dead", c_api::dead());
    row.u64("not_bullet", c_api::not_bullet());
    row.u64("elsewhere", c_api::elsewhere());
    row.u64("no_block", c_api::no_block());
    row.u64("first", c_api::first());
    row.u64("moved", c_api::moved());
    row.u64("snaps", c_api::snaps());
    row.u64("reparented", c_api::reparented());
    row.u64("frames", c_api::frames());
    row.u64("swapped", c_api::swapped());
    row.u64("restores", c_api::restores());
    row.u64("stale", c_api::stale());
    row.u64("gone", c_api::gone());
    row.u64("clamped", c_api::clamped());
    row.u64("own", c_api::own());
    row.key("lead_m");
    row.append_general(c_api::lead_last(), 3);
    row.append_text("/");
    row.append_general(c_api::lead_max(), 3);
    row.general("disp_m", c_api::disp_max(), 4);
    row.u64("probe", c_api::probe());
    row.u64("probe_refused", c_api::probe_refused());
    row.u64("full", c_api::full());
    row.u64("foreign", c_api::foreign());
    row.u64("nested", c_api::nested());
    row.i64("failures", c_api::failures());
    row.int("restored", c_api::restored());
}

/// Write the last, integer mean and largest elapsed time, even before the first complete frame.
fn timing(row: &mut Row, key: &str, clock: &Timing, count: extern "C" fn() -> u64) {
    row.key(key);
    row.append_u64(clock.last.get());
    row.append_text("/");
    row.append_u64(if count() != 0 { clock.sum.get() / count() } else { 0 });
    row.append_text("/");
    row.append_u64(clock.max.get());
}

/// Average over observed ends near a drawn ship.
fn mean(sum: &x4::Cell<f64>) -> f64 {
    if STATE.hits.get() != 0 { sum.get() / STATE.hits.get() as f64 } else { 0.0 }
}

/// Append timing and the local and ahead corrections to the common counters.
pub fn status(row: &mut Row) {
    counters(row);
    timing(row, "sample_us", &STATE.sample, c_api::samples);
    timing(row, "apply_us", &STATE.apply, c_api::frames);
    row.int("bend", c_api::bend_rule());
    row.u64("bent", c_api::bent());
    row.key("bend_m");
    row.append_general(c_api::bend_last(), 3);
    row.append_text("/");
    row.append_general(c_api::bend_max(), 3);
    row.key("aims");
    row.append_u64(STATE.aimed.get());
    row.append_text("/");
    row.append_u64(STATE.aims.get());
    row.u64("ahead_from", STATE.ahead_from.get());
    row.u64("ahead_to", STATE.ahead_to.get());
    row.key("hits");
    row.append_u64(STATE.hits.get());
    row.append_text(":");
    row.append_fixed(mean(&STATE.hit_sum), 2);
    row.append_text(":");
    row.append_fixed(STATE.hit_max.get(), 1);
    row.append_text(":");
    row.append_fixed(mean(&STATE.hit_lead), 1);
}
