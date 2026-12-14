//! The walking character's scene: before a walking update, X4's JPH::CharacterVirtual is moved into the scene its
//! player's zone answers now, when it was made in another (C's vsc_fpc_rescene in view_scenes/walk.h).
use core::sync::atomic::Ordering;

use x4::Address;
use x4::data::{
    character_virtual, character_wrapper, first_person_controller, movement_controller, physics_scene,
};

use super::c_api::{self, CHARACTER_HOLDER_CHARACTER};
use super::scene_resolve;
use super::state::STATE;
use super::types::ZONE;

/// Move the FPC's character into its player's zone's scene (C's vsc_fpc_rescene); counts what it did.
pub fn character_set(fpc: Address) {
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
    let zone = c_api::ancestor(owner, ZONE);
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
