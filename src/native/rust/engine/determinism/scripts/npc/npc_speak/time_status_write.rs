//! The SPEECH_TIME status row and its rows.
use x4::{Ordering, Row};

use super::c_api;
use super::state::STATE;
use super::types::SPEECH_TIME_RING;

/// The kind texts by WORLD_KEY_* (an unknown kind reads "none").
const KINDS: [&str; 3] = ["saved", "created", "none"];

/// Rows published so far (C's interlocked read of speech_time_published).
pub fn published_read() -> i64 {
    STATE.deadline.time_published.load(Ordering::SeqCst)
}

/// armed, installed, routed, flagged, unportable, foreign_thread, failures, rows (C's speech_time_status).
pub fn status_write(row: &mut Row<'_>) {
    let deadline = &STATE.deadline;
    row.int("armed", deadline.time_armed.load(Ordering::SeqCst))
        .int("installed", c_api::deadline_installed())
        .i64("routed", deadline.time_routed.load(Ordering::SeqCst))
        .i64("flagged", deadline.time_flagged.load(Ordering::SeqCst))
        .i64("unportable", deadline.time_unportable.load(Ordering::SeqCst))
        .i64("foreign_thread", deadline.time_foreign_thread.load(Ordering::SeqCst))
        .i64("failures", deadline.time_failures.load(Ordering::SeqCst))
        .i64("rows", deadline.time_published.load(Ordering::SeqCst));
}

/// Row `index` of `published` (index below published): "evicted" once the ring has passed it, else its fields
/// (C's speech_time_row_text after its bound check).
pub fn row_write(index: u64, published: i64, row: &mut Row<'_>) {
    let ring = SPEECH_TIME_RING as i64;
    if published > ring && index < (published - ring) as u64 {
        row.u64("index", index).text("evicted", "1");
        return;
    }
    let r = STATE.deadline.time_rows.at((index % SPEECH_TIME_RING as u64) as usize);
    row.u64("index", index)
        .u64("tick", r.tick)
        .hex64("key", r.key)
        .text("kind", KINDS[if r.klass < 3 { r.klass as usize } else { 2 }])
        .uint("page", r.page)
        .uint("line", r.line)
        .hex64("duration", r.duration)
        .hex64("start", r.start)
        .hex64("clock", r.clock)
        .uint("early", r.early);
}
