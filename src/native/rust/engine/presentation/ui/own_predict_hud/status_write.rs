//! The OWN_PREDICT_HUD row: the arm, the scope, the entry, the counts, and own_predict's HUD counts and offset.
use x4::Row;

use super::c_api;
use super::state::STATE;

/// armed= why= open= entry= restored= ui_calls= enters= applied= exact= provisional= stale= refused= nested=
/// unbalanced= forced= outside= offset=<3 decimals> (C: ophud_status).
pub fn status(row: &mut Row) {
    row.int("armed", STATE.armed.raw());
    row.ctext("why", STATE.why.get());
    row.int("open", STATE.open.raw());
    row.int("entry", STATE.ui_installed.raw());
    row.int("restored", STATE.restored.raw());
    row.u64("ui_calls", STATE.ui_calls.get());
    row.u64("enters", STATE.enters.get());
    row.u64("applied", STATE.applied.get());
    row.u64("exact", c_api::hud_exact());
    row.u64("provisional", c_api::hud_provisional());
    row.u64("stale", c_api::hud_stale());
    row.u64("refused", c_api::hud_refused());
    row.u64("nested", STATE.nested.get());
    row.u64("unbalanced", STATE.unbalanced.get());
    row.u64("forced", STATE.forced.get());
    row.u64("outside", STATE.outside.get());
    row.fixed("offset", c_api::hud_offset(), 3);
}
