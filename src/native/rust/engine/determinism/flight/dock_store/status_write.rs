//! The DOCK_STORE status row (C: dks_status).
use x4::{Ordering, Row};

use super::state::{Refusal, STATE};
use super::types::{ABOARD, LAST, PAD, ROW_SLOTS, WHY_NAMES};

/// A refusal as "why:slot@tick" ("-" for the reason while there is none).
fn append_refusal(row: &mut Row<'_>, refusal: Refusal) {
    row.append_text(if refusal.slot != 0 { WHY_NAMES[refusal.why as usize] } else { "-" });
    row.append_text(":");
    row.append_uint(refusal.slot);
    row.append_text("@");
    row.append_u64(refusal.tick);
}

/// The row into `row` (begun and ended by the caller).
pub fn write_status(row: &mut Row<'_>) {
    row.int("installed", STATE.installed.get());
    row.int("observe", STATE.observe.get());
    row.i64("calls", STATE.calls.load(Ordering::SeqCst));
    row.i64("may", STATE.allowed.load(Ordering::SeqCst));
    row.key("refused");
    for (n, why) in [ABOARD, PAD, LAST].into_iter().enumerate() {
        if n != 0 {
            row.append_text("/");
        }
        row.append_i64(STATE.refused[why as usize].load(Ordering::SeqCst));
    }
    row.key("slots");
    for (n, count) in STATE.slots[1..=ROW_SLOTS].iter().enumerate() {
        if n != 0 {
            row.append_text("/");
        }
        row.append_i64(count.load(Ordering::SeqCst));
    }
    row.key("first");
    append_refusal(row, STATE.first.get());
    row.key("last");
    append_refusal(row, STATE.last.get());
    row.ctext("why", STATE.why.get());
    row.ctext("check", STATE.check_why.get());
}
