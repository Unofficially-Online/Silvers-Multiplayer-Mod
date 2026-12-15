//! The walk camera's fragment of pilot_present's PILOT_INPUTS present row, written as C's status calls wrote it.
use x4::{Ordering, Row};

use super::state::STATE;

/// " walk_cam=<on>/<scopes>/<other>/<lost>[/<vtable>] seat_cam=<on>/<scopes>/<whole>/<shake>/<long>
/// cam_aged=<aged>/<faults>" (pwcam_status).
pub fn status(row: &mut Row) {
    row.key("walk_cam").append_int(STATE.on.raw());
    row.append_text("/").append_i64(STATE.scopes.load(Ordering::Relaxed));
    row.append_text("/").append_i64(STATE.other.load(Ordering::Relaxed));
    row.append_text("/").append_i64(STATE.lost.load(Ordering::Relaxed));
    let other_vtable = STATE.other_vtable.get();
    if other_vtable != 0 {
        row.append_text("/").append_hex(other_vtable);
    }
    row.key("seat_cam").append_int(STATE.seat_on.raw());
    row.append_text("/").append_i64(STATE.seat_scopes.load(Ordering::Relaxed));
    row.append_text("/").append_i64(STATE.seat_whole.load(Ordering::Relaxed));
    row.append_text("/").append_i64(STATE.seat_shake.load(Ordering::Relaxed));
    row.append_text("/").append_i64(STATE.long.load(Ordering::Relaxed));
    row.key("cam_aged").append_i64(STATE.aged.load(Ordering::Relaxed));
    row.append_text("/").append_i64(STATE.age_faults.load(Ordering::Relaxed));
    if STATE.foreign.is_set() {
        row.append_text(" cam_foreign=X4_VR:GetOffset/").append_i64(STATE.holds.load(Ordering::Relaxed));
        row.append_text("/").append_i64(STATE.hold_lost.load(Ordering::Relaxed));
    }
}
