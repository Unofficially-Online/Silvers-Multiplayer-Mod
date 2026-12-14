//! Diagnostics for the extended camera sample.
use x4::Row;

use super::{c_api as c, types};

/// Report the current zone and child counts followed by limits and cumulative totals.
pub fn status(row: &mut Row) {
    row.int("on", c::wide_on.get());
    row.uint("zones", c::far_count.get());
    row.u64("zones_max", c::far_zones_max.get());
    row.uint("items", c::far_items.get());
    row.u64("items_max", c::far_items_max.get());
    row.u64("samples", c::far_samples.get());
    row.u64("walked", c::far_walked.get());
    row.u64("beyond", c::far_beyond.get());
    row.u64("capped", c::far_capped.get());
    row.u64("no_sector", c::far_no_sector.get());
    row.u64("shots", c::far_shots.get());
    row.fixed("reach_m", types::FAR, 0);
    row.uint("near", c::near_items.get());
    row.u64("near_max", c::near_items_max.get());
    row.u64("near_capped", c::near_capped.get());
    row.u64("claimed", c::claimed_n.get());
}
