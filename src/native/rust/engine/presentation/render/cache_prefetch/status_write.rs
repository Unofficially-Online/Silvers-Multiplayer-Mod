//! CACHE_PREFETCH activity over the completed gate steps since arm or the last sample.
use core::sync::atomic::Ordering::Relaxed;

use x4::Row;

use super::state::{ISSUED, SINCE, STATE, TAIL, WINDOW, stage_name};

/// Completed steps, hints and hook hits. A reset invalidates the interval.
const fn counts(since: u64, tick: u64, issued: u64, tail: u64) -> (u64, u64, u64) {
    if tick <= since { (0, 0, 0) } else { (tick - since, issued, issued.saturating_add(tail)) }
}

// A sparse status window, a short vector, an armed row and a tick reset.
const _: () = {
    assert!(matches!(counts(30, 34, 15, 5), (4, 15, 20)));
    assert!(matches!(counts(34, 35, 0, 2), (1, 0, 2)));
    assert!(matches!(counts(35, 35, 3, 2), (0, 0, 0)));
    assert!(matches!(counts(35, 1, 3, 2), (0, 0, 0)));
};

/// Hits count hook entries. Repeated reads preserve a partial step, and a tick reset discards it.
/// PREFETCHT0 provides no CPU cache hit feedback.
fn activity(row: &mut Row<'_>, tick: u64) {
    let since = SINCE.swap(tick, Relaxed);
    let (steps, issued, hits) = if tick == since {
        (0, 0, 0)
    } else {
        let total = ISSUED.load(Relaxed);
        counts(since, tick, total.wrapping_sub(WINDOW.swap(total, Relaxed)), TAIL.swap(0, Relaxed))
    };
    row.append_text(" hit_kind=hook");
    row.u64("steps", steps);
    row.u64("issued", issued);
    row.u64("hits", hits);
    if steps != 0 {
        row.fixed("issued_per_step", issued as f64 / steps as f64, 2);
        row.fixed("hits_per_step", hits as f64 / steps as f64, 2);
    }
}

/// The row into `row`.
pub fn status(row: &mut Row<'_>) {
    if STATE.counting.load(Relaxed) != 0 {
        if STATE.counting.load(Relaxed) == super::cache_verify::VERIFY {
            super::cache_verify::status(row);
        } else {
            super::cache_clean::status(row);
        }
        row.append_text(" installed=").append_uint(STATE.installed.load(Relaxed));
        return;
    }
    let installed = STATE.installed.load(Relaxed);
    row.append_text("CACHE_PREFETCH k=")
        .append_uint(STATE.k.load(Relaxed))
        .append_text(" installed=")
        .append_uint(installed)
        .append_text(" stage=")
        .append_text(stage_name())
        .append_text(" installs=")
        .append_u64(STATE.installs.load(Relaxed))
        .append_text(" restores=")
        .append_u64(STATE.restores.load(Relaxed));
    if installed != 0 {
        activity(row, x4::gate::tick());
    }
}
