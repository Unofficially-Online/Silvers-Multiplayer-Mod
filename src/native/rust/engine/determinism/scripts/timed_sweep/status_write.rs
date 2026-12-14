//! Timed sweep's status row and its observed rows (C: tsw_status, tsw_row_text).
use x4::{Ordering, Row};

use super::c_api;
use super::state::STATE;
use super::types::{BY_NAMES, MODE_OBSERVE, MODE_ON, ROWS, RingRow, RowView, TIME_DECIMALS};

/// TIMED_SWEEP: mode, installed, intact, why, sim/hash, local, by (seven scopes), passed, rows.
pub fn status(row: &mut Row<'_>) {
    let mode = STATE.mode.get();
    row.text(
        "mode",
        if mode == MODE_ON {
            "on"
        } else if mode == MODE_OBSERVE {
            "observe"
        } else {
            "off"
        },
    );
    row.int("installed", STATE.installed.raw());
    row.int("intact", c_api::intact());
    row.ctext("why", STATE.why.get());
    row.key("sim");
    row.append_i64(STATE.sim.load(Ordering::SeqCst));
    row.append_text("/");
    row.append_hex64(STATE.hash.load(Ordering::SeqCst) as u64);
    row.i64("local", STATE.local.load(Ordering::SeqCst));
    row.key("by");
    for (k, count) in STATE.by.iter().enumerate() {
        if k > 0 {
            row.append_text("/");
        }
        row.append_i64(count.load(Ordering::SeqCst));
    }
    row.i64("passed", STATE.passed.load(Ordering::SeqCst));
    row.i64("rows", STATE.rows.load(Ordering::SeqCst));
}

/// What row `index` shows: missing past the last, evicted when overwritten, else the ring's copy (under its lock).
/// C compares the index as a signed number: an index of 2^63 or more is not "past the last" (FOUND-BUGS).
pub fn row_view(index: u64) -> RowView {
    let count = STATE.rows.load(Ordering::SeqCst);
    if index as i64 >= count {
        return RowView::Missing;
    }
    if count > ROWS as i64 && index < (count - ROWS as i64) as u64 {
        return RowView::Evicted;
    }
    let mut ring_row = RingRow::default();
    c_api::ring_at(index, &mut ring_row);
    RowView::Row(ring_row)
}

/// The text of an evicted row: its index and the mark.
pub fn evicted(row: &mut Row<'_>, index: u64) {
    row.u64("index", index);
    row.text("evicted", "1");
}

/// The text of a ring row: index, step, scope, swept and the three times.
pub fn ring_row(row: &mut Row<'_>, index: u64, ring_row: &RingRow) {
    row.u64("index", index);
    row.u64("tick", ring_row.tick);
    row.text("scope", BY_NAMES.get(ring_row.by as usize).copied().unwrap_or("?"));
    row.uint("swept", ring_row.swept);
    row.fixed("next", ring_row.next, TIME_DECIMALS);
    row.fixed("now", ring_row.now, TIME_DECIMALS);
    row.fixed("after", ring_row.after, TIME_DECIMALS);
}

/// The row of `index` into a fresh row; 0 when missing.
pub fn row_text(index: u64, row: &mut Row<'_>) -> i32 {
    match row_view(index) {
        RowView::Missing => 0,
        RowView::Evicted => {
            evicted(row, index);
            row.end()
        }
        RowView::Row(ring) => {
            ring_row(row, index, &ring);
            row.end()
        }
    }
}
