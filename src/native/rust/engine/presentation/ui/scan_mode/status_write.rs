//! The SCAN_MODE row: armed, each slot's mode / scan / progress, the mode's counters, the deep scan's counters.
use x4::data::player;
use x4::{Address, Row};

use super::c_api;
use super::mode_read::mode_on;
use super::state::STATE;
use super::types::SLOT_TEXT_BYTES;

/// The bytes of the slots' text (C: PILOT_SLOTS * 96 + 2).
const SLOTS_TEXT_BYTES: usize = c_api::PLAYER_SLOTS as usize * SLOT_TEXT_BYTES + 2;

/// One slot's "k:mode/scanning/progress" after `row`'s last item (C's snprintf "%s%u:%d/%d/%.2f").
fn append_slot(row: &mut Row, i: u32) {
    let player_object = if c_api::armed() { c_api::slot_player(i + 1) } else { Address::new(0) };
    let mut target = 0usize;
    let mut progress = 0.0f32;
    if !player_object.is_null() {
        target = player_object.offset(player::SCAN_TARGET).read::<usize>().unwrap_or(0);
        progress = player_object.offset(player::SCAN_PROGRESS).read::<f32>().unwrap_or(0.0);
    }
    if i != 0 {
        row.append_text(",");
    }
    row.append_uint(i + 1);
    row.append_text(":");
    row.append_int(i32::from(mode_on(i + 1)));
    row.append_text("/");
    row.append_int(i32::from(target != 0));
    row.append_text("/");
    row.format_f64(c"%.2f", f64::from(if target != 0 { progress } else { 0.0 }));
}

/// armed= slots= starts= stops= left= unavailable= why= scan= scan_why= (C: scm_status).
pub fn status(row: &mut Row) {
    let mut slots = [0u8; SLOTS_TEXT_BYTES];
    let length = {
        let mut part = Row::begin(&mut slots);
        let mut i = 0;
        while i < c_api::PLAYER_SLOTS
            && i < c_api::slot_count()
            && part.len() + SLOT_TEXT_BYTES <= SLOTS_TEXT_BYTES
        {
            append_slot(&mut part, i);
            i += 1;
        }
        part.len()
    };
    row.int("armed", i32::from(c_api::armed()));
    row.chars("slots", if length == 0 { b"-" } else { &slots[..length] });
    row.u64("starts", c_api::starts());
    row.u64("stops", c_api::stops());
    row.u64("left", c_api::left());
    row.u64("unavailable", c_api::unavailable());
    row.ctext("why", STATE.why.get());
    row.key("scan");
    row.append_int(i32::from(c_api::scan_on()));
    for count in
        [STATE.scan_ticks.get(), STATE.scan_finished.get(), STATE.scan_aborted.get(), STATE.scan_lost.get()]
    {
        row.append_text("/");
        row.append_u64(count);
    }
    row.ctext("scan_why", STATE.scan_why.get());
    super::hud_apply::status(row);
}
