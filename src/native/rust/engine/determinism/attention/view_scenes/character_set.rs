//! The walking character's scene: before a walking update, X4's JPH::CharacterVirtual is moved into the scene its
//! player's zone answers now, when it was made in another (C's vsc_fpc_rescene in view_scenes/walk.h); a
//! teleport's arrival gets its sector's scene at once (C's vsc_arrival_note).
use core::sync::atomic::Ordering;

use x4::Address;
use x4::data::{
    character_virtual, character_wrapper, first_person_controller, movement_controller, physics_scene,
};

use super::c_api::{self, CHARACTER_HOLDER_CHARACTER};
use super::scene_resolve;
use super::state::STATE;
use super::table_latch::points_count;
use super::types::{SECTOR, ZONE};

/// A teleport's arrival (native_gate_teleport_arrival_scene; pilot_teleport's move and board): its sector's table
/// scene at once, anchored at the room's zone (C's vsc_arrival_note).
pub fn arrival_note(slot: u32, room: Address) {
    // P_k is moved into a room inside the tick while its latched view point stays in the sector it left until the
    // next latch; its walking character, moved into its zone's scene before each walking update, had no scene
    // there and fell. The arrival (the room, the slot's view index) is noted until the next latch.
    if !STATE.arrival_on.is_set()
        || !STATE.armed.is_set()
        || room.is_null()
        || slot < 2
        || STATE.active.load(Ordering::SeqCst) == 0
    {
        return;
    }
    let Some(view) = (1..points_count()).find(|&i| u32::from(c_api::view_slot(i as u32)) == slot) else {
        return;
    };
    STATE.arrival_room.set(room);
    STATE.arrival_view.set(view as u32);
    STATE.arrivals.bump();
    // The first placement can precede the latch: the character gets a destination scene now. Making the scene
    // alone does not perform the player's room entry.
    let zone = c_api::ancestor(room, ZONE);
    let sector = c_api::ancestor(room, SECTOR);
    if !zone.is_null() && !sector.is_null() && scene_resolve::scene_of(zone).is_null() {
        let _ = scene_resolve::lazy_scene(sector);
    }
}

/// Move the FPC's character into its player's zone's scene (C's vsc_fpc_rescene); counts what it did.
pub fn character_set(fpc: Address) {
    character_set_at(fpc, Address::NULL);
}

/// `character_set`, with a destination (a walking slot's room entry): that room's zone's scene, before X4's
/// handler places the character there (C's vsc_fpc_rescene_at).
pub fn character_set_at(fpc: Address, destination: Address) {
    if fpc.is_null() || !STATE.armed.is_set() || STATE.active.load(Ordering::SeqCst) == 0 {
        return;
    }
    match fpc.offset(first_person_controller::proposed::CHARACTER_MADE).read::<u8>() {
        Some(made) if made != 0 => {}
        _ => return,
    }
    let wrapper = match fpc.offset(first_person_controller::proposed::CHARACTER).read::<Address>() {
        Some(wrapper) if !wrapper.is_null() => wrapper,
        _ => return,
    };
    let owner = match fpc.offset(movement_controller::OWNER).read::<Address>() {
        Some(owner) if !owner.is_null() => owner,
        _ => return,
    };
    let zone = c_api::ancestor(if destination.is_null() { owner } else { destination }, ZONE);
    let scene = scene_resolve::scene_of(zone);
    match wrapper.offset(character_wrapper::proposed::SCENE).read::<Address>() {
        Some(now) if now != scene => {}
        _ => return,
    }
    let Some((system, character)) = character_find(scene, wrapper) else {
        STATE.fpc_none.fetch_add(1, Ordering::SeqCst);
        return;
    };
    match character.offset(character_virtual::INNER_BODY_ID).read::<u32>() {
        Some(u32::MAX) => {}
        _ => {
            STATE.fpc_inner.fetch_add(1, Ordering::SeqCst);
            return;
        }
    }
    character.offset(character_virtual::SYSTEM).store_plain(system);
    wrapper.offset(character_wrapper::proposed::SCENE).store_plain(scene);
    STATE.fpc_moved.fetch_add(1, Ordering::SeqCst);
}

/// The scene's PhysicsSystem and the character behind the wrapper, in C's read order; None when any is missing.
fn character_find(scene: Address, wrapper: Address) -> Option<(Address, Address)> {
    if scene.is_null() {
        return None;
    }
    let system = scene.offset(physics_scene::proposed::SYSTEM).read::<Address>().filter(|s| !s.is_null())?;
    let holder = wrapper.read::<Address>().filter(|h| !h.is_null())?;
    let character = holder.offset(CHARACTER_HOLDER_CHARACTER).read::<Address>().filter(|c| !c.is_null())?;
    Some((system, character))
}
