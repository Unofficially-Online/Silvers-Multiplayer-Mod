//! The FACTION_PRESENT row, written as C's status calls wrote it.
use x4::{Ordering, Row};

use super::c_api;
use super::state::STATE;

/// "armed= open= slot= swaps= refused= changed= broken= known= info= sim= cast= discovered= why=" (fpres_status).
pub fn status(row: &mut Row) {
    row.int("armed", STATE.armed.raw());
    row.int("open", c_api::open());
    row.uint("slot", STATE.slot_last.get());
    row.i64("swaps", STATE.swaps.load(Ordering::SeqCst));
    row.i64("refused", STATE.refused.load(Ordering::SeqCst));
    row.i64("changed", STATE.changed.load(Ordering::SeqCst));
    row.i64("broken", STATE.broken.load(Ordering::SeqCst));
    row.i64("known", STATE.known_shared.load(Ordering::SeqCst));
    row.i64("info", STATE.info_own.load(Ordering::SeqCst));
    row.i64("sim", STATE.sim_scopes.load(Ordering::SeqCst));
    row.i64("cast", STATE.cast_player.load(Ordering::SeqCst));
    row.i64("discovered", STATE.discovered.load(Ordering::SeqCst));
    row.ctext("why", STATE.why.get());
}
