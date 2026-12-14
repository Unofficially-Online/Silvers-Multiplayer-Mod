//! The PILOT_TRAVEL status row, written as C's snprintf calls wrote it.
use x4::{AtomicI64, Ordering, Row};

use super::c_api;
use super::state::STATE;
use super::types::ROWS;

/// A counter's value.
fn count(counter: &AtomicI64) -> i64 {
    counter.load(Ordering::SeqCst)
}

/// The counters `values` joined by "/".
fn append_joined(row: &mut Row, values: &[AtomicI64]) {
    for (i, value) in values.iter().enumerate() {
        if i > 0 {
            row.append_text("/");
        }
        row.append_i64(count(value));
    }
}

/// The head: "installed= calls= slot= scoped= inside= busy= refused= stops= told= activity= deferred= resumed=
/// cruise= why= check= last=".
fn head(row: &mut Row) {
    let c = &STATE.counts;
    row.append_text("installed=").append_int(c_api::installed()).append_text(" calls=");
    append_joined(row, &c.calls);
    row.append_text(" slot=");
    append_joined(row, &c.slot_calls);
    row.append_text(" scoped=");
    append_joined(row, &c.scoped);
    row.append_text(" inside=").append_i64(count(&c.inside)).append_text(" busy=").append_i64(count(&c.busy));
    row.append_text(" refused=")
        .append_i64(count(&c.refused))
        .append_text(" stops=")
        .append_i64(count(&c.stops));
    row.append_text(" told=").append_i64(count(&c.told)).append_text(" activity=");
    row.append_i64(c_api::activity_told()).append_text(" deferred=").append_i64(c_api::travel_deferred());
    row.append_text(" resumed=").append_i64(count(&c.resumed)).append_text(" cruise=");
    row.append_i64(count(&c.cruise_slots)).append_text("/").append_i64(count(&c.cruise_calls));
    row.append_text(" why=")
        .append_ctext(c_api::why())
        .append_text(" check=")
        .append_ctext(c_api::check_why());
    row.append_text(" last=");
}

/// The row: the head, then the last rows "tick:site:slot:before>after:mode" while the text fits, "-" for none
/// (ptrv_status).
pub fn status(row: &mut Row) {
    head(row);
    let total = count(&STATE.counts.row_count);
    let first = if total > ROWS as i64 { total - ROWS as i64 } else { 0 };
    let mut j = first;
    while !row.is_empty() && row.fits() && j < total {
        let note = &STATE.rows[(j as u64 % ROWS as u64) as usize];
        if j > first {
            row.append_text(",");
        }
        row.append_u64(note.tick.get()).append_text(":").append_uint(u32::from(note.site.get()));
        row.append_text(":").append_uint(u32::from(note.slot.get())).append_text(":");
        row.append_uint(u32::from(note.before.get()))
            .append_text(">")
            .append_uint(u32::from(note.after.get()));
        let mode = note.mode.get();
        row.append_text(":").append_char(if mode != 0 { mode } else { b'?' });
        j += 1;
    }
    if total == 0 && !row.is_empty() && row.fits() {
        row.append_text("-");
    }
}
