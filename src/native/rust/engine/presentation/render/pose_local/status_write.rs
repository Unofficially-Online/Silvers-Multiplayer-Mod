//! POSE_LOCAL counts undrawn bodies since the last row. A battle can have no such bodies.
use core::sync::atomic::Ordering::Relaxed;

use x4::Row;

use super::state::{STATE, stage_name};

/// The counts since the last row, then zeroed: visits, skips, collisions.
fn take() -> (u64, u64, u64) {
    (STATE.visits.swap(0, Relaxed), STATE.skips.swap(0, Relaxed), STATE.collisions.swap(0, Relaxed))
}

/// The row into `row`.
pub fn status(row: &mut Row<'_>) {
    let (visits, skips, collisions) = take();
    let stage = stage_name();
    row.append_text("POSE_LOCAL mode=")
        .append_uint(STATE.mode.load(Relaxed))
        .append_text(" k=")
        .append_uint(STATE.k.load(Relaxed))
        .append_text(" installed=")
        .append_uint(STATE.installed.load(Relaxed))
        .append_text(" stage=")
        .append_text(stage)
        .append_text(" visits=")
        .append_u64(visits)
        .append_text(" skips=")
        .append_u64(skips)
        .append_text(" collisions=")
        .append_u64(collisions)
        .append_text(" test_scene=docked_at_a_wharf/on_foot");
}
