//! The receipt's PSTOCK_1 part of this tick (C: pilot_stock/frame_text.h): PSTOCK_1:tick:events:hash:flight:
//! settings, then |S<k>:events:hash:flight per stock slot 2..N ('h' for the flight of a slot whose ship is
//! its sector's, native_gate_hybrid), then the other modules' parts. Clients compare it byte for byte: never
//! reorder.
use core::ffi::{c_int, c_uint};

use x4::Row;

use super::c_api::{self, PILOT_SLOTS};

/// The receipt part into `out` (0-ended, cut as snprintf cuts); its length, 0 when cut or a part fails (C:
/// pstk_frame_text).
pub fn frame_text(out: &mut [u8]) -> c_int {
    let mut row = Row::begin(out);
    row.append_text("PSTOCK_1:")
        .append_u64(c_api::frame_tick())
        .append_text(":")
        .append_uint(c_api::frame_events())
        .append_text(":")
        .append_hex64(c_api::frame_hash())
        .append_text(":")
        .append_uint(c_api::flight())
        .append_text(":")
        .append_hex64(c_api::receipt_settings());
    let last_slot = c_uint::try_from(PILOT_SLOTS).expect("PILOT_SLOTS");
    for slot in 2..=last_slot {
        if !row.fits() {
            break;
        }
        let row_index = slot - 1;
        if (c_api::slot_mask() >> row_index) & 1 == 0 {
            continue;
        }
        let fresh = c_api::slot_frame_tick(row_index) == c_api::frame_tick();
        let private = c_api::hybrid_private(slot);
        let (events, hash) = if fresh {
            (c_api::slot_frame_count(row_index), c_api::slot_frame_hash(row_index))
        } else {
            (0, 0)
        };
        row.append_text("|S")
            .append_uint(slot)
            .append_text(":")
            .append_uint(events)
            .append_text(":")
            .append_hex64(hash)
            .append_text(":");
        if private {
            row.append_text("h");
        } else {
            row.append_uint(c_api::slot_frame_flight(row_index));
        }
    }
    if row.fits() && c_api::foot_armed() {
        let mut more = 0;
        row.write_part(|rest| {
            more = c_api::foot_frame_text(rest);
            more
        });
        if more == 0 {
            return 0;
        }
    }
    if row.fits() && c_api::foot_slots_armed() {
        let mut more = 0;
        row.write_part(|rest| {
            more = c_api::foot_slots_frame_text(rest);
            more
        });
        if more == 0 {
            return 0;
        }
    }
    if row.fits() && c_api::death_armed() {
        row.append_text("|D").append_hex(c_api::death_dead());
    }
    if row.fits() {
        let mut more = 0;
        row.write_part(|rest| {
            more = c_api::seta_frame_text(rest);
            more
        });
        if more < 0 {
            return 0;
        }
    }
    row.end()
}
