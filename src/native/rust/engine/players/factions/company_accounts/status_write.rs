//! The COMPANY_ACCOUNTS row: armed, installed, the three counters, why.
use x4::{Ordering, Row};

use super::state::STATE;

/// The row's fields in C's order (cacc_status).
pub fn status(row: &mut Row<'_>) {
    row.int("armed", STATE.armed.raw());
    row.int("installed", STATE.installed.raw());
    row.i64("company", STATE.company.load(Ordering::SeqCst));
    row.i64("same", STATE.same.load(Ordering::SeqCst));
    row.i64("asked", STATE.asked.load(Ordering::SeqCst));
    row.ctext("why", STATE.why.get());
}
