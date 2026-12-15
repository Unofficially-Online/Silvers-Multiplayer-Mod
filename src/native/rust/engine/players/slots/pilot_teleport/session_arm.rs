//! Arming: X4's functions from the image, the module's state reset and the entry installed, before the first tick.
use x4::{CText, Ordering, data, os};

use super::c_api;
use super::entry_install::install;
use super::pins_verify::pins;
use super::state::STATE;
use super::types::DIGEST_DOMAIN;

/// X4's functions from the running image (ptele_use_image).
fn use_image() {
    let functions = &STATE.functions;
    functions
        .room_handler
        .set(Some(data::entity::proposed::pin::TRANSPORT_TO_ROOM_AT_OFFSET_WHOLE.as_c_fn()));
    functions.set_camera.set(Some(data::universe::proposed::function::SET_CAMERA.as_c_fn()));
    functions.teleport_to.set(Some(data::player::proposed::function::TELEPORT_TO.as_c_fn()));
    functions.may.set(Some(data::player::proposed::function::MAY_TELEPORT_TO.as_c_fn()));
    functions.notice.set(Some(data::ui::proposed::function::NOTICE_ACTION.as_c_fn()));
}

/// The arming's reset of every counter, slot and row (C's assignments and memset, in its order).
fn reset() {
    c_api::set_failed(0);
    STATE.failed_slot.set(0);
    STATE.picker_slot.set(0);
    STATE.why.set(CText::of(c"-"));
    STATE.digest.set(DIGEST_DOMAIN);
    for slot in &STATE.slots {
        slot.applied.store(0, Ordering::SeqCst);
        slot.held.store(0, Ordering::SeqCst);
        slot.room.set(0);
        slot.board.set(0);
        slot.board_flag.set(0);
        slot.board_room.set(x4::Address::NULL);
        slot.board_id.set(0);
        slot.board_tick.set(0);
        for float in &slot.board_place.floats {
            float.set(0.0);
        }
    }
    let counts = &STATE.counts;
    for counter in [
        &counts.applied,
        &counts.held,
        &counts.refused,
        &counts.passed,
        &counts.cameras_back,
        &counts.taken_off,
        &counts.kept,
    ] {
        counter.store(0, Ordering::SeqCst);
    }
    STATE.rows.count.set(0);
    counts.rows_dropped.store(0, Ordering::SeqCst);
    for counter in [&counts.board_noted, &counts.board_done, &counts.board_gone] {
        counter.store(0, Ordering::SeqCst);
    }
    for counter in
        [&counts.keys, &counts.keys_moved, &counts.keys_none, &counts.keys_refused, &counts.keys_busy]
    {
        counter.store(0, Ordering::SeqCst);
    }
}

/// Arming with the functions in place (tests set theirs): after gate.pilot_foot_slots and gate.pilot_foot_bodies,
/// before the first tick; an identical rerun answers true (ptele_arm_using).
pub fn arm_using() -> bool {
    if STATE.armed.get() != 0 {
        return true;
    }
    if c_api::foot_armed() == 0 {
        return c_api::arm_refuse(CText::of(c"teleport_without_foot_slots")) != 0;
    }
    if c_api::body_armed() == 0 {
        return c_api::arm_refuse(CText::of(c"teleport_without_bodies")) != 0;
    }
    if !c_api::room_handler_set()
        || !c_api::set_camera_set()
        || (STATE.room_entry.get() != 0
            && (c_api::body_calls_set() == 0 || c_api::body_entry_calls_set() == 0))
    {
        return c_api::arm_refuse(CText::of(c"teleport_functions")) != 0;
    }
    reset();
    if !install(true) {
        return c_api::arm_refuse(CText::of(c"teleport_entry")) != 0;
    }
    c_api::set_moved_note();
    c_api::set_fade_site();
    STATE.stage.set(CText::of(c"armed"));
    STATE.armed.set(1);
    true
}

/// gate.pilot_teleport's arming: on the UI thread before the first tick, the pins, X4's functions and the room
/// entry switch, then arm_using; armed with the other room entry: refused (ptele_arm).
pub fn arm(entry: bool) -> bool {
    if STATE.armed.get() != 0 && STATE.room_entry.get() != i32::from(entry) {
        return c_api::arm_refuse(CText::of(c"teleport_settings")) != 0;
    }
    if STATE.armed.get() == 0 {
        if c_api::issued() != 0 {
            return c_api::arm_refuse(CText::of(c"teleport_after_first_tick")) != 0;
        }
        if os::thread_id() != c_api::ui_thread() {
            return c_api::arm_refuse(CText::of(c"thread")) != 0;
        }
        if !pins() {
            c_api::arm_why_pins(c_api::pin_failed_rva());
            return false;
        }
        use_image();
        STATE.room_entry.set(i32::from(entry));
    }
    arm_using()
}
