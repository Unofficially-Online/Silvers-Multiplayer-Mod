//! The HUD zone's fragment of pilot_present's PILOT_INPUTS present row, written as C's status calls wrote it.
use x4::{Ordering, Row, c::is};

use super::c_api;
use super::state::STATE;

/// " hud_zone=<on>/<passes>/<rescans>/<scanners>/<faults>/<other>/<nozone>[/u<unreadable>][/<from>><to>]
/// hud_events=<installed>[x]/<zone>/<section>/<deferred>/<skipped>/<forced>/<rng>" (phz_status).
pub fn status(row: &mut Row) {
    row.key("hud_zone").append_int(STATE.on.raw());
    row.append_text("/").append_i64(STATE.passes.load(Ordering::Relaxed));
    row.append_text("/").append_i64(STATE.rescans.load(Ordering::Relaxed));
    row.append_text("/").append_uint(STATE.last_scanners.get());
    row.append_text("/").append_i64(STATE.faults.load(Ordering::Relaxed));
    row.append_text("/").append_i64(STATE.other.load(Ordering::Relaxed));
    row.append_text("/").append_i64(STATE.nozone.load(Ordering::Relaxed));
    let unreadable = STATE.unreadable.load(Ordering::Relaxed);
    if unreadable != 0 {
        row.append_text("/u").append_i64(unreadable);
    }
    if STATE.rescans.load(Ordering::Relaxed) != 0 {
        row.append_text("/").append_hex_u64(STATE.last_from.get());
        row.append_text(">").append_hex_u64(STATE.last_to.get());
    }
    if row.fits() {
        row.key("hud_events").append_int(c_api::events_installed());
        row.append_text(if is(c_api::events_intact()) { "" } else { "x" });
        row.append_text("/").append_i64(c_api::ev_zone());
        row.append_text("/").append_i64(c_api::ev_section());
        row.append_text("/").append_i64(c_api::ev_deferred());
        row.append_text("/").append_i64(c_api::ev_skipped());
        row.append_text("/").append_i64(c_api::ev_forced());
        row.append_text("/").append_i64(c_api::ev_rng());
    }
}
