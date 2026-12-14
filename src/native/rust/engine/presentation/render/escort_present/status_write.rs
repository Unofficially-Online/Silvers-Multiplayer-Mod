//! The ESCORT_PRESENT row, written as C's status calls wrote it.
use x4::{Ordering, Row};

use super::state::STATE;

/// "armed=<0|1> set=<n> sets=<n> rel=<n> map=<n> why=<reason>" (esc_status; its caller answers status_end).
pub fn status(row: &mut Row) {
    row.int("armed", STATE.armed.raw());
    row.int("set", STATE.count.load(Ordering::SeqCst));
    row.i64("sets", STATE.sets.load(Ordering::Relaxed));
    row.i64("rel", STATE.rel_hits.load(Ordering::Relaxed));
    row.i64("map", STATE.map_hits.load(Ordering::Relaxed));
    row.ctext("why", STATE.why.get());
}
