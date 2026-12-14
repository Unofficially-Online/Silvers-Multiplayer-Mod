//! The measurement of every slot 10 call: the first map camera's drawn entry against the last one, the picture's
//! age, per frame kind and per status window.
use x4::Address;

use super::c_api;
use super::cameras_find::map_cameras;
use super::state::STATE;
use super::types::ENTRY_BYTES;
use x4::data;

/// Counts one frame of `kind` reading bank `bank` (uif_measure).
pub fn measure(kind: usize, bank: u32) {
    let mut cameras = [Address::NULL; 1];
    let mut holomaps = [Address::NULL; 1];
    if bank > 1 || map_cameras(&mut cameras, &mut holomaps) == 0 {
        STATE.seen_valid.set(0);
        return;
    }
    let block = cameras[0]
        .offset(data::camera::VIEW_BANKS)
        .offset(bank as usize * data::camera::proposed::VIEW_BANK_BYTES as usize);
    let mut entries = block.offset(data::camera_view_bank::proposed::ENTRIES);
    let mut entry = [0u8; ENTRY_BYTES];
    let Some(capacity) = c_api::sample_word(block.offset(data::camera_view_bank::proposed::CAPACITY)) else {
        STATE.seen_valid.set(0);
        return;
    };
    match c_api::sample_word(block.offset(data::camera_view_bank::proposed::COUNT)) {
        Some(count) if count != 0 => {}
        _ => {
            STATE.seen_valid.set(0);
            return;
        }
    }
    if capacity != u64::from(data::view_entry_vector::proposed::INLINE_CAPACITY) {
        match c_api::sample_word(block.offset(data::camera_view_bank::proposed::ENTRIES)) {
            Some(heap) => entries = Address::new(heap as usize),
            None => {
                STATE.seen_valid.set(0);
                return;
            }
        }
    }
    if !c_api::sample_bytes(entries, &mut entry) {
        STATE.seen_valid.set(0);
        return;
    }
    let moved = STATE.seen_valid.get() != 0
        && STATE.seen_camera.get() == cameras[0]
        && STATE.seen_entry.get() != entry;
    STATE.seen_entry.set(entry);
    STATE.seen_camera.set(cameras[0]);
    STATE.seen_valid.set(1);
    window_count(kind, moved);
}

/// Adds one measured frame of `kind` (moved or not) with the picture's age to the kind's and the window's counts.
fn window_count(kind: usize, moved: bool) {
    let now = c_api::qpc();
    let map_at = STATE.map_at.get();
    let age = if map_at != 0 && now > map_at { c_api::us_of(now.wrapping_sub(map_at)) } else { 0 };
    STATE.map_frames.set_at(kind, STATE.map_frames.at(kind).wrapping_add(1));
    STATE.age_sum_us.set_at(kind, STATE.age_sum_us.at(kind).wrapping_add(age));
    if age > STATE.age_max_us.at(kind) {
        STATE.age_max_us.set_at(kind, age);
    }
    STATE.win_frames.set(STATE.win_frames.get().wrapping_add(1));
    STATE.win_age_sum_us.set(STATE.win_age_sum_us.get().wrapping_add(age));
    if moved {
        STATE.map_moved.set_at(kind, STATE.map_moved.at(kind).wrapping_add(1));
        STATE.win_moved.set(STATE.win_moved.get().wrapping_add(1));
    }
}
