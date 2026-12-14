//! The wide-list and zone-sort counters, timings and cached-plan summary.
use x4::{Row, float, os};

use super::c_api as c;
use super::state::FREQUENCY;
use super::types::{SORT, WIDE};

/// Match the counter conversion's double multiplication, division and upper clamp in that order.
fn micros(ticks: u64) -> u64 {
    if FREQUENCY.get() == 0 {
        FREQUENCY.set(os::performance_frequency());
    }
    let freq = FREQUENCY.get();
    let us = if freq > 0 { ticks as f64 * 1_000_000.0 / freq as f64 } else { 0.0 };
    if us >= 1.8e19 { u64::MAX } else { float::to_u64_c(us) }
}

/// The maximum is sampled before beginning the row.
pub fn longest() -> u64 {
    micros(c::step_qpc_max.get())
}

/// The current unnamed count and longest step saturate at the unsigned field limit.
pub fn status(row: &mut Row<'_>, longest: u64) {
    let mode = match c::mode.get() {
        WIDE => "wide",
        SORT => "sort",
        _ => "off",
    };
    row.text("mode", mode);
    row.int("armed", c::armed.get());
    row.int("installed", c::installed.get());
    row.int("active", c::active());
    row.int("restored", c::restored.get());
    row.u64("calls", c::calls.get());
    row.u64("kept", c::kept.get());
    row.u64("entries", c::entries.get());
    row.u64("direct", c::direct.get());
    row.u64("flushes", c::flushes.get());
    row.u64("late", c::late.get());
    row.u64("max", c::max.get());
    row.uint("pending", c::pending.get());
    row.u64("sorts", c::sorts.get());
    row.u64("settles", c::settles.get());
    row.u64("sectors", c::sectors.get());
    row.u64("moved", c::moved.get());
    row.u64("unnamed", c::unmapped.get());
    row.hex64("order", c::order_hash.get());
    row.int("permuted", c::permuted.get());
    row.ctext("stage", c::stage());
    row.i64("failures", c::failures());
    row.uint("unnamed_now", c::unnamed_now.get().min(u32::MAX as u64) as u32);
    row.key("sort_us");
    row.append_u64(micros(c::sort_qpc.get()));
    row.append_text("/");
    row.append_uint(longest.min(u32::MAX as u64) as u32);
    row.key("plans");
    row.append_u64(c::plan_hits.get());
    row.append_text("/");
    row.append_u64(c::plan_misses.get());
    row.u64("asks", c::plan_asks.get());
}
