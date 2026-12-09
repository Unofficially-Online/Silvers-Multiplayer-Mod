//! The VIEW_EVENTS status row (C's vev_status): dropped= counts cockpit/external/external_target/floating.
use core::sync::atomic::Ordering;

use x4::Row;
use x4::c::c_int;

use super::state::STATE;

/// The row; its length (C's status_end).
pub fn status_write(row: &mut Row<'_>) -> c_int {
    row.int("installed", STATE.installed.raw());
    row.int("on", STATE.on.load(Ordering::Relaxed));
    row.key("dropped");
    row.append_i64(STATE.dropped[0].load(Ordering::Relaxed));
    row.append_text("/");
    row.append_i64(STATE.dropped[1].load(Ordering::Relaxed));
    row.append_text("/");
    row.append_i64(STATE.dropped[2].load(Ordering::Relaxed));
    row.append_text("/");
    row.append_i64(STATE.dropped[3].load(Ordering::Relaxed));
    row.i64("passed", STATE.passed.load(Ordering::Relaxed));
    row.ctext("why", STATE.why.get());
    row.end()
}
