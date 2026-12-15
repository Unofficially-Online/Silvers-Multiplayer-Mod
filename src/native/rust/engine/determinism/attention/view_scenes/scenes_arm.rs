//! The scenes made at the first frame: B from the image, C, D (E..) new, as X4 makes its own (C's vsc_create).
use x4::Address;
use x4::data::physics_scene;
use x4::image;

use super::c_api::{self, EXTRA_SCENES};
use super::state::STATE;
use super::table_latch;
use super::types::*;

/// How many new scenes: C and D, or one per further slot beyond four (C's vsc_extra_count).
pub fn extra_count() -> u32 {
    let slots = c_api::pilot_slot_count();
    let wanted = if slots > 4 { slots - 2 } else { 2 };
    wanted.min(EXTRA_SCENES as u32)
}

/// One new scene: X4's allocation and constructor, named "Cutscene" like B (C's vsc_new_scene).
fn scene_new() -> Address {
    let place = c_api::allocate(SCENE_BYTES);
    if place.is_null() {
        return Address::NULL;
    }
    let name = SceneName::CUTSCENE;
    c_api::scene_create(place, &name, 0, BODY_CAPACITY, BODY_CAPACITY, BODY_CAPACITY)
}

/// B read from the image, the new scenes made, the table and A's pin cleared; false when B is not there yet or a
/// scene could not be made (C's vsc_create).
pub fn scenes_arm() -> bool {
    let b = match image::read_global::<Address>(&physics_scene::global::CUTSCENE) {
        Some(b) if !b.is_null() => b,
        _ => return false,
    };
    let mut made = [Address::NULL; EXTRA_SCENES];
    let count = extra_count() as usize;
    for scene in made.iter_mut().take(count) {
        *scene = scene_new();
        if scene.is_null() {
            return false;
        }
    }
    for entry in &STATE.entries {
        entry.clear();
    }
    STATE.entries[0].scene.set(b);
    table_latch::views_forget();
    STATE.a.clear();
    if let Some(a) = image::read_global::<Address>(&physics_scene::global::MAIN) {
        STATE.a.scene.set(a);
    }
    for (i, &scene) in made.iter().enumerate().take(count) {
        STATE.entries[1 + i].scene.set(scene);
        c_api::extra_scene_set(i as u32, scene);
    }
    STATE.a_keep_on.set(a_keep_read());
    STATE.created.set(true);
    true
}

/// X4LS_SCENE_A_KEEP: on unless it is "0" (C's vsc_a_keep_read).
fn a_keep_read() -> bool {
    let mut text = [0u8; 8];
    !(x4::net::environment_variable(c"X4LS_SCENE_A_KEEP", &mut text) == 1 && text[0] == b'0')
}
