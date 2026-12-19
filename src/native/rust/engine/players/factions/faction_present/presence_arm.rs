//! Arming and restore: the pins, the three entries, the discoveries; at the session's end every patch back.
use x4::data::{character_library, info_manager, known_set, ui_player};
use x4::patch;
use x4::{CText, Ordering};

use super::c_api;
use super::entries_install::{cast_install, info_install, known_install, pins};
use super::state::STATE;
use super::types::JUMP_BYTES;

/// The session's end: the discoveries off, the six patches back to X4's (fpres_restore).
pub fn restore() {
    super::vision_install::restore();
    if c_api::after_connect_is_discover() != 0 {
        c_api::after_connect_clear();
    }
    let base = c_api::pnat_base();
    let target = ui_player::proposed::site::RELATION_OF_COMPONENT_ENTRY;
    if STATE.target_installed.is_set()
        && patch::swap_block(base, target.rva, &STATE.target_patched.get(), &target.original()[..JUMP_BYTES])
    {
        STATE.target_installed.set(false);
    }
    let hostile = ui_player::proposed::site::HOSTILE_TO_PLAYER_ENTRY;
    if STATE.hostile_installed.is_set()
        && patch::swap_block(
            base,
            hostile.rva,
            &STATE.hostile_patched.get(),
            &hostile.original()[..JUMP_BYTES],
        )
    {
        STATE.hostile_installed.set(false);
    }
    let ui_owner = ui_player::proposed::site::FACTION_OF_PLAYER_ENTITY_OWNER_JUMP;
    if STATE.ui_owner_installed.is_set()
        && patch::swap_block(
            base,
            ui_owner.rva,
            &STATE.ui_owner_patched.get(),
            &ui_owner.original()[..JUMP_BYTES],
        )
    {
        STATE.ui_owner_installed.set(false);
    }
    let cast = character_library::proposed::site::FIND_DEFINITION_ENTRY.rva;
    if STATE.cast_installed.is_set()
        && patch::swap_block(base, cast, &STATE.cast_patched.get(), &c_api::cast_head())
    {
        STATE.cast_installed.set(false);
    }
    let info = info_manager::proposed::site::IS_UNLOCKED_FOR_PLAYER_ENTRY.rva;
    if STATE.info_installed.is_set()
        && patch::swap_block(base, info, &STATE.info_patched.get(), &c_api::info_head()[..JUMP_BYTES])
    {
        STATE.info_installed.set(false);
    }
    let known = known_set::proposed::site::CONTAINS_ENTRY.rva;
    if STATE.known_installed.is_set()
        && patch::swap_block(base, known, &STATE.known_patched.get(), &c_api::known_head()[..JUMP_BYTES])
    {
        STATE.known_installed.set(false);
    }
}

/// gate.faction_present(1): the pins, the three entries, the discoveries; true armed, else the reason
/// (fpres_arm).
pub fn arm() -> bool {
    if STATE.armed.is_set() {
        return true;
    }
    if !pins() {
        STATE.why.set(CText::of(c"pins"));
        return false;
    }
    for counter in [
        &STATE.swaps,
        &STATE.refused,
        &STATE.changed,
        &STATE.broken,
        &STATE.known_shared,
        &STATE.info_own,
        &STATE.sim_scopes,
        &STATE.cast_player,
        &STATE.ui_owner_answers,
        &STATE.hostile_answers,
        &STATE.hostile_scoped,
        &STATE.target_answers,
    ] {
        counter.store(0, Ordering::SeqCst);
    }
    STATE.why.set(CText::of(c"-"));
    STATE.slot_last.set(0);
    if !known_install() || !info_install() || !cast_install() {
        restore();
        return false;
    }
    STATE.armed.set(true);
    STATE.discovered.store(0, Ordering::SeqCst);
    c_api::after_connect_set();
    true
}
