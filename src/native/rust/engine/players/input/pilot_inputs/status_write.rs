//! Per-frame, pending and full pilot diagnostics, in the order parsed by the probe.
use x4::Row;

use super::c_api as c;
use super::types::{BYTES, LOCAL_RING, SCRIPT, SLOTS, WIRE};
use super::{presence_write, record_encode, records_latch};

/// Include only locally captured proposals that have not reached their apply tick.
pub fn pending(row: &mut Row<'_>) {
    row.append_text("frame_tick=").append_u64(c::frame_tick.get());
    for i in 0..LOCAL_RING {
        if !row.fits() {
            break;
        }
        if c::local_used(i) == 0 || c::local_apply(i) <= c::frame_tick.get() {
            continue;
        }
        let mut hex = [0; 2 * BYTES + 1];
        record_encode::hex(&c::local_packet(i), &mut hex);
        row.append_text(" ").append_u64(c::local_capture(i));
        row.append_text(":").append_u64(c::local_apply(i));
        row.append_text(":").append_chars(&hex[..2 * BYTES]);
    }
}

/// Sample both worker counters with the same interlocked reads as the frame receipt.
pub fn frame(row: &mut Row<'_>) {
    row.append_text("PILOT_1:").append_u64(c::frame_tick.get());
    row.append_text(":").append_i64(c::read_frame_applied());
    row.append_text(":").append_hex64(c::read_frame_receipt() as u64);
}

/// The first group of counters describes the window and the work received by its slots.
fn window(row: &mut Row<'_>) {
    row.append_text("armed=").append_int(c::armed.get());
    row.append_text(" installed=").append_int(c::installed.get());
    row.append_text(" live=").append_int(c::live_value());
    row.append_text(" source=").append_text(match c::source.get() {
        WIRE => "wire",
        SCRIPT => "script",
        _ => "none",
    });
    row.append_text(" delay=").append_uint(c::delay.get());
    row.append_text(" window=").append_u64(c::start.get());
    row.append_text("-").append_u64(c::stop.get());
    row.append_text(" slots=").append_uint(c::slot_count.get());
    row.append_text(" frames=").append_u64(c::frames.get());
    row.append_text(" frame_tick=").append_u64(c::frame_tick.get());
    row.append_text(" frame_applied=").append_i64(c::applied_now());
    row.append_text(" frame_receipt=").append_hex64(c::receipt_now() as u64);
    row.append_text(" applied=").append_i64(c::applied_total());
    row.append_text(" receipt=").append_hex64(c::receipt_total() as u64);
    row.append_text(" calls=").append_i64(c::calls_total());
    row.append_text(" missing=").append_i64(c::missing_total());
    row.append_text(" late=").append_i64(c::late_total());
    row.append_text(" unresolved=").append_i64(c::unresolved_total());
    row.append_text(" no_solver=").append_i64(c::no_solver_total());
    row.append_text(" bad_limits=").append_i64(c::bad_limits_total());
    row.append_text(" forced=").append_i64(c::forced_total());
    row.append_text(" staged=").append_i64(c::staged_total());
    row.append_text(" captures=").append_i64(c::capture_total());
    row.append_text(" local_pending=").append_uint(records_latch::pending(c::frame_tick.get()));
}

/// Control ownership, parking observations and restoration results precede the slot list.
fn controls(row: &mut Row<'_>) {
    row.append_text(" suppress=").append_uint(c::suppress.get());
    row.append_text(" controls_owned=").append_int(c::controls_owned.get());
    row.append_text(" park=").append_uint(c::controls_base.get());
    row.append_text("/").append_uint(c::controls_seen.get());
    row.append_text("/").append_uint(c::controls_contexts.get());
    row.append_text("/").append_uint(c::controls_flight.get());
    row.append_text("/").append_uint(c::controls_authority.get());
    row.append_text(" retakes=").append_i64(c::retakes_total());
    row.append_text(" refreshes=").append_i64(c::refreshes_total());
    row.append_text(" ui_passes=").append_i64(c::ui_passes_total());
    row.append_text(" neutral=").append_i64(c::neutral_total());
    row.append_text(" open=").append_i64(c::open_value());
    row.append_text(" restore_open=").append_i64(c::restore_open.get());
    row.append_text(" restored=").append_int(c::restored.get());
    row.append_text(" stage=").append_ctext(c::stage_text());
    row.append_text(" failures=").append_i64(c::failure_total());
}

/// Slot labels use one-based player numbers and the saved ID always occupies sixteen digits.
fn slots(row: &mut Row<'_>) {
    let mut i = 0;
    while row.fits() && i < c::slot_count.get() {
        let index = i as usize;
        row.append_text(" s").append_uint(i + 1);
        row.append_text("=").append_hex64(c::saved_id(index));
        row.append_text("/").append_uint(c::resolved(index));
        row.append_text("/").append_uint(c::driving(index));
        row.append_text("/").append_uint(c::is_player(index));
        row.append_text("/").append_i64(c::slot_count_for(index, 0));
        row.append_text("/").append_i64(c::slot_count_for(index, 1));
        i += 1;
    }
}

/// The stop row asks for a resume reason where the running row asks for the completion bit.
pub fn join(row: &mut Row<'_>, stopped: bool) {
    if row.fits() && c::absent.get() != 0 {
        presence_write::status(row);
    }
    if row.fits() && c::join_has_text() != 0 {
        row.append_text(" join_controls=").append_ctext(c::join_text());
    }
    if row.fits() && c::resume_enabled.get() != 0 {
        row.append_text(" join_resume=");
        if stopped {
            row.append_ctext(c::resume_why());
        } else {
            row.append_int(c::resume_done.get());
        }
    }
}

/// Dropped slots include the first capture that the relay stopped admitting.
fn drops(row: &mut Row<'_>) {
    row.append_text(" dropped=").append_hex(c::dropped.get());
    row.append_text(" drop_skips=").append_i64(c::drop_skips());
    for i in 0..SLOTS {
        if !row.fits() {
            break;
        }
        if c::dropped.get() >> i & 1 != 0 {
            row.append_text(" drop").append_uint(i + 1);
            row.append_text("=").append_u64(c::drop_from(i as usize));
        }
    }
}

/// Stop immediately on a short write, including a neighbour's zero return.
pub fn status(row: &mut Row<'_>) {
    window(row);
    controls(row);
    slots(row);
    join(row, false);
    if row.fits() && c::dropped.get() != 0 {
        drops(row);
    }
    if row.fits() && c::device_armed() != 0 {
        row.write_part(c::device_row);
    }
    if row.fits() && c::native_armed() != 0 {
        row.write_part(c::native_row);
    }
}
