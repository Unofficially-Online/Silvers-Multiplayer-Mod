//! The " waypoint=" part of the MPP status row (C: amw_status).
use x4::{Ordering, Row};

use super::state::STATE;

/// installed/answered/native/none/refreshes/refused/why, continuing the caller's row.
pub fn status(row: &mut Row<'_>) {
    let counts = &STATE.counts;
    row.key("waypoint");
    row.append_int(STATE.installed.get());
    for counter in [&counts.answered, &counts.native, &counts.none, &counts.refreshes, &counts.refused] {
        row.append_text("/");
        row.append_i64(counter.load(Ordering::Relaxed));
    }
    row.append_text("/");
    row.append_ctext(STATE.why.get());
}
