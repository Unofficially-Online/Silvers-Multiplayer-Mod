//! The GRAVIDAR_POSTS status row.
use core::ffi::c_int;
use core::sync::atomic::Ordering;

use x4::Row;

use super::state::STATE;

/// armed= active= posts= changes= timers= rows= dropped= unmapped= oversize= homeless= absent= failures= digest=.
pub fn status(row: &mut Row<'_>) -> c_int {
    row.int("armed", STATE.armed.raw());
    row.int("active", STATE.active.load(Ordering::SeqCst));
    row.u64("posts", STATE.posts.get());
    row.u64("changes", STATE.changes.get());
    row.u64("timers", STATE.timers.get());
    row.i64("rows", STATE.rows.load(Ordering::SeqCst));
    row.u64("dropped", STATE.dropped.get());
    row.u64("unmapped", STATE.unmapped.get());
    row.u64("oversize", STATE.oversize.get());
    row.u64("homeless", STATE.homeless.get());
    row.u64("absent", STATE.absent.get());
    row.u64("failures", STATE.failures.get());
    row.hex64("digest", STATE.digest.get());
    row.end()
}
