//! The step watch's status row (gate.step_watch_status; swatch_status).
use x4::{Ordering, Row};

use super::c_api;
use super::state::STATE;

/// The status row: arming, the counts, the open hang, the stage (swatch_status).
pub fn status(row: &mut Row<'_>) {
    let counts = &STATE.counts;
    row.int("armed", STATE.arming.armed.get());
    row.uint("threshold_ms", STATE.arming.threshold_ms.get());
    row.i64("hangs", counts.hangs.load(Ordering::SeqCst));
    row.i64("logged", counts.logged.load(Ordering::SeqCst));
    row.i64("lines", counts.lines.load(Ordering::SeqCst));
    row.i64("longest_ms", counts.longest_ms.load(Ordering::SeqCst));
    row.int("open", STATE.stretch.open.get());
    row.i64("samples", counts.samples.load(Ordering::SeqCst));
    row.i64("failed", counts.failed.load(Ordering::SeqCst));
    row.i64("faults", counts.faults.load(Ordering::SeqCst));
    row.uint("modules", c_api::module_count());
    row.i64("polls", counts.polls.load(Ordering::SeqCst));
    row.ctext("stage", STATE.arming.stage.get());
    row.i64("thread_lines", counts.thread_lines.load(Ordering::SeqCst));
    row.i64("thread_takes", counts.thread_takes.load(Ordering::SeqCst));
    row.uint("loaders", STATE.looks.loader_count.get());
    row.i64("busy_sent", counts.busy_sent.load(Ordering::SeqCst));
}
