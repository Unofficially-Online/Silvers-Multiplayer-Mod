//! The PLAYER_COLOURS row, written as C's status call wrote it.
use x4::{Ordering, Row};

use super::state::STATE;

/// "armed=.. set=.. sets=.. checks=.. injected=.. failed=.. hud=.. rel=.. held=.. map=.. kept=.. why=..[ error=..]"
/// (pcol_status; its caller answers status_end).
pub fn status(row: &mut Row) {
    row.int("armed", STATE.armed.raw());
    row.int("set", STATE.count.load(Ordering::SeqCst));
    row.i64("sets", STATE.sets.load(Ordering::Relaxed));
    row.i64("checks", STATE.checks.load(Ordering::Relaxed));
    row.i64("injected", STATE.injected.load(Ordering::Relaxed));
    row.i64("failed", STATE.inject_failed.load(Ordering::Relaxed));
    row.int("hud", STATE.hud_ok.load(Ordering::SeqCst));
    row.i64("rel", STATE.relation_hits.load(Ordering::Relaxed));
    row.i64("held", STATE.relation_held.load(Ordering::Relaxed));
    row.i64("map", STATE.icon_hits.load(Ordering::Relaxed));
    row.i64("kept", STATE.icon_kept.load(Ordering::Relaxed));
    row.ctext("why", STATE.why.get());
    let error = STATE.error.get().map(|byte| byte as u8);
    if error[0] != 0 {
        row.append_text(" error=").append_chars(&error);
    }
}
