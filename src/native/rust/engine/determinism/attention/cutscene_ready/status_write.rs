//! The CUTSCENE_READY status row (C's cr_status): site= is the two site bytes (850f X4's, e990 ours), last= the
//! ID and tick of the last post.
use core::sync::atomic::Ordering;

use x4::Row;
use x4::c::c_int;

use super::site_read;
use super::state::STATE;

/// The row; its length (C's status_end).
pub fn status_write(row: &mut Row<'_>) -> c_int {
    row.int("armed", STATE.armed.raw());
    let site = if STATE.base.get().is_null() { 0 } else { site_read::site_read() };
    row.hex_digits("site", u32::from(site), 4);
    row.u64("seen", STATE.seen.get());
    row.u64("posted", STATE.posted.get());
    row.u64("dropped", STATE.dropped.get());
    row.u64("frames", STATE.frames.get());
    row.key("last");
    row.append_u64(STATE.last_id.get());
    row.append_text("/t");
    row.append_u64(STATE.last_tick.get());
    row.int("restored", STATE.restored.raw());
    row.ctext("stage", STATE.stage.get());
    row.i64("failures", STATE.failures.load(Ordering::Relaxed));
    row.end()
}
