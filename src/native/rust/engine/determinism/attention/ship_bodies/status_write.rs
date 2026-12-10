//! The SHIP_BODIES status row (sbody_status): asks the rule asked; near it said yes; self the ship was a view
//! point's; no_time the thread had none.
use x4::{Ordering, Row};

use super::state::STATE;

/// The row, as C's status builder calls wrote it.
pub fn status_write(row: &mut Row) {
    row.int("installed", STATE.installed.raw());
    row.i64("asks", STATE.asks.load(Ordering::SeqCst));
    row.i64("near", STATE.near.load(Ordering::SeqCst));
    row.i64("self", STATE.own_ship.load(Ordering::SeqCst));
    row.i64("no_time", STATE.no_time.load(Ordering::SeqCst));
    row.ctext("why", STATE.why.get());
    row.ctext("check", STATE.check_why.get());
}
