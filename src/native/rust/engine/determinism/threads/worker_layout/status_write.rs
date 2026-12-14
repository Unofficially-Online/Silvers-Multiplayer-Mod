//! The WORKER_LAYOUT status row (C: wlay_status; the caller answers the row's whole length, status_length).
use x4::{Ordering, Row};

use super::state::STATE;

/// The row into `row` (begun and ended by the caller).
pub fn write_status(row: &mut Row<'_>) {
    let (layout, native, next) = (STATE.layout.get(), STATE.native.get(), STATE.next.get());
    row.int("armed", STATE.armed.raw());
    row.int("applied", STATE.applied.raw());
    row.uint("workers", STATE.workers.get());
    row.uint("native_workers", STATE.native_workers.get());
    row.key("layout");
    row.append_uint(layout[0]).append_text("+").append_uint(layout[1]);
    row.key("native");
    row.append_uint(native[0]).append_text("+").append_uint(native[1]);
    row.uint("pc", STATE.pc.get());
    row.key("next");
    row.append_uint(next[0]).append_text("/").append_uint(next[1]);
    row.u64("pending", STATE.pending_agents.get());
    row.key("jolt");
    row.append_int(STATE.jolt.raw()).append_text(":").append_int(STATE.jolt_value.load(Ordering::SeqCst));
    row.int("restored", STATE.restored.raw());
    row.u64("at", STATE.pass_at_tick.get());
    row.ctext("stage", STATE.stage.get());
}
