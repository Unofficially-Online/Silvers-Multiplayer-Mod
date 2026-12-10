//! The compslot part of the UI_REPLAY status row: claims, counters and the last class.
use x4::Row;

use super::c_api;
use super::state::{STATE, count};

/// The row's fields from captured to instant= (uics_status_part).
fn status_part(row: &mut Row<'_>) {
    let counts = &STATE.counts;
    row.append_text(":").append_i64(count(&counts.captured));
    row.append_text(":").append_i64(count(&counts.refused));
    row.append_text(":").append_i64(count(&counts.applied));
    row.append_text(":").append_i64(count(&counts.stale));
    row.append_text(":").append_i64(count(&counts.passed));
    row.hex("last", STATE.call.last.get());
    row.key("seat").append_i64(count(&counts.seat_clicks));
    row.append_text(":").append_i64(count(&counts.seat_forced));
    row.append_text(":").append_i64(count(&counts.seat_plain));
    row.key("instant");
}

/// compslot=<on>:<claimed>:<captured>:<refused>:<applied>:<stale>:<passed> last= seat= instant= terminal= hack=
/// bombs= other_seats= goto= posts_aboard= talk= scans= (uics_status, continuing the UI_REPLAY row).
pub fn status(row: &mut Row<'_>) {
    let counts = &STATE.counts;
    let arming = &STATE.arming;
    row.key("compslot").append_int(arming.on.raw());
    row.append_text(":").append_int(c_api::claimed_export(arming.export_index.get()));
    status_part(row);
    row.append_int(c_api::claimed_action(arming.action_index.get()));
    row.append_text(":").append_i64(count(&counts.instant));
    row.key("terminal").append_int(c_api::claimed_transport(arming.transport_index.get()));
    row.append_text(":").append_i64(count(&counts.menus));
    row.append_text(":").append_i64(count(&counts.transports));
    row.key("hack").append_int(c_api::claimed_hack(arming.hack_index.get()));
    row.append_text(":").append_i64(count(&counts.hack_menus));
    row.append_text(":").append_i64(count(&counts.hack_refused));
    row.append_text(":").append_i64(count(&counts.hack_captured));
    row.append_text(":").append_i64(count(&counts.hack_applied));
    row.append_text(":").append_i64(count(&counts.hack_stale));
    row.key("bombs").append_i64(count(&counts.bomb_applied));
    row.append_text(":").append_i64(count(&counts.bomb_stale));
    row.i64("other_seats", count(&counts.other_seats));
    if row.fits() {
        row.key("goto").append_int(c_api::claimed_teleport(arming.teleport_index.get()));
        row.append_text(":").append_i64(count(&counts.goto_captured));
        row.append_text(":").append_i64(count(&counts.goto_refused));
        row.append_text(":").append_i64(count(&counts.goto_applied));
        row.append_text(":").append_i64(count(&counts.goto_stale));
    }
    row.i64("posts_aboard", count(&counts.posts_aboard));
    row.key("talk").append_i64(count(&counts.talks));
    row.append_text(":").append_i64(count(&counts.talks_taken));
    row.i64("scans", count(&counts.scans));
}
