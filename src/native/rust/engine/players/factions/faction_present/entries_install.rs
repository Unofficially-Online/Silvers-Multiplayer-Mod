//! Pins and the six patches' installs: each entry's jump to its wrapper and its trampoline on pilot_slots' near
//! page (the relation answer's on our own page) in one write session, then the entry's jump by one 16-byte
//! compare-and-swap.
use core::ffi::CStr;

use x4::data::{character_library, faction_table, info_manager, known_set, ui_player};
use x4::hook::Code;
use x4::patch::{self, CodeWriter};
use x4::{Address, CText, image};

use super::c_api;
use super::state::STATE;
use super::types::*;

/// Records why the arming was refused; always false.
fn refuse(why: &'static CStr) -> bool {
    STATE.why.set(CText::of(why));
    false
}

/// The pinned bytes of this build, and the faction table's address in the inlined lookup (fpres_pins).
pub fn pins() -> bool {
    let base = c_api::pnat_base();
    if base.is_null() {
        return false;
    }
    for i in 0..c_api::pin_count() {
        let (rva, bytes, size) = c_api::pin_at(i);
        if !image::bytes_are_in(base, rva, &bytes[..size]) {
            return false;
        }
    }
    let field = faction_table::proposed::LOOKUP_LAYOUT_SIZE;
    let rel = image::address_in(base, field).load_plain::<i32>();
    // the rel32 field ends 4 bytes on; X4REL from there
    image::rel(field + 4, rel) == faction_table::global::INSTANCE.rva
}

/// pilot_slots' page, allocated when there is none yet; None (why=page) when none can be.
fn slots_page() -> Option<x4::patch::CodePage<PAGE_BYTES>> {
    if c_api::slots_page().is_null() && c_api::slots_page_alloc().is_null() {
        refuse(c"page");
        return None;
    }
    c_api::slots_code_page()
}

/// The entry's jump at `entry` to the page's stub at `stub`, swapped in for X4's head; false (why) refused.
fn entry_swap(
    entry: u32,
    stub: u32,
    head: &[u8],
    patched_into: &x4::Cell<[u8; JUMP_BYTES]>,
    why: &'static CStr,
) -> bool {
    let base = c_api::pnat_base();
    let page = c_api::slots_code_page().expect("pslot_page");
    let at = page.address_at(stub).expect("pslot_page stub");
    let patched = patch::jump_bytes(patch::rel32(image::address_in(base, entry), at));
    patched_into.set(patched);
    if !patch::swap_block(base, entry, &head[..JUMP_BYTES], &patched) {
        return refuse(why);
    }
    true
}

/// The "known to" trampoline: the test for all, its short jump as a near `jne` to the same place, then on.
fn known_trampoline(code: &mut CodeWriter<PAGE_BYTES>, head: &[u8; LONG_HEAD_BYTES], start: Address) -> bool {
    let base = c_api::pnat_base();
    let yes = image::address_in(base, known_set::proposed::CONTAINS_YES);
    let after = start.offset(KNOWN_TEST_BYTES + NEAR_JNE_BYTES);
    let rel = (yes.value() as i64).wrapping_sub(after.value() as i64) as i32;
    let mut jne = [0x0f, 0x85, 0, 0, 0, 0];
    jne[2..].copy_from_slice(&rel.to_le_bytes());
    let resume =
        image::address_in(base, known_set::proposed::site::CONTAINS_ENTRY.rva).offset(LONG_HEAD_BYTES);
    code.copy(KNOWN_TRAMPOLINE, &head[..KNOWN_TEST_BYTES])
        && code.copy(KNOWN_TRAMPOLINE + KNOWN_TEST_BYTES as u32, &jne)
        && code.jump_back(KNOWN_TRAMPOLINE + (KNOWN_TEST_BYTES + NEAR_JNE_BYTES) as u32, resume)
}

/// The "known to" entry through the near page's stub (fpres_known_install).
pub fn known_install() -> bool {
    if STATE.known_installed.is_set() {
        return true;
    }
    let Some(page) = slots_page() else {
        return false;
    };
    let base = c_api::pnat_base();
    let head = c_api::known_head();
    let entry = known_set::proposed::site::CONTAINS_ENTRY.rva;
    if !c_api::pin_holds_in(base, &known_set::proposed::pin::CONTAINS)
        || !image::bytes_are_in(base, entry, &head)
    {
        return refuse(c"known_pin");
    }
    let start = page.address_at(KNOWN_TRAMPOLINE).expect("pslot_page trampoline");
    let known: Code = c_api::known_code();
    if !page.write(|code| code.jump(KNOWN_STUB, known) && known_trampoline(code, &head, start)) {
        return refuse(c"protect");
    }
    if !entry_swap(entry, KNOWN_STUB, &head, &STATE.known_patched, c"known_entry") {
        return false;
    }
    STATE.known_installed.set(true);
    true
}

/// The character lookup's entry through the near page's stub, its first instruction on a trampoline
/// (fpres_cast_install).
pub fn cast_install() -> bool {
    if STATE.cast_installed.is_set() {
        return true;
    }
    let Some(page) = slots_page() else {
        return false;
    };
    let base = c_api::pnat_base();
    let head = c_api::cast_head();
    let entry = character_library::proposed::site::FIND_DEFINITION_ENTRY.rva;
    if !c_api::pin_holds_in(base, &character_library::proposed::function::FIND_DEFINITION)
        || !image::bytes_are_in(base, entry, &head)
    {
        return refuse(c"cast_pin");
    }
    let resume = image::address_in(base, entry).offset(JUMP_BYTES);
    let cast: Code = c_api::cast_code();
    let written = page.write(|code| {
        code.jump(CAST_STUB, cast)
            && code.copy(CAST_TRAMPOLINE, &head)
            && code.jump_back(CAST_TRAMPOLINE + JUMP_BYTES as u32, resume)
    });
    if !written {
        return refuse(c"protect");
    }
    if !entry_swap(entry, CAST_STUB, &head, &STATE.cast_patched, c"cast_entry") {
        return false;
    }
    STATE.cast_installed.set(true);
    true
}

/// The info test's entry through the near page's stub, its first two instructions on a trampoline
/// (fpres_info_install).
pub fn info_install() -> bool {
    if STATE.info_installed.is_set() {
        return true;
    }
    let Some(page) = slots_page() else {
        return false;
    };
    let base = c_api::pnat_base();
    let head = c_api::info_head();
    let entry = info_manager::proposed::site::IS_UNLOCKED_FOR_PLAYER_ENTRY.rva;
    if !c_api::pin_holds_in(base, &info_manager::proposed::function::IS_UNLOCKED_FOR_PLAYER)
        || !image::bytes_are_in(base, entry, &head)
    {
        return refuse(c"info_pin");
    }
    let resume = image::address_in(base, entry).offset(LONG_HEAD_BYTES);
    let info: Code = c_api::info_code();
    let written = page.write(|code| {
        code.jump(INFO_STUB, info)
            && code.copy(INFO_TRAMPOLINE, &head)
            && code.jump_back(INFO_TRAMPOLINE + LONG_HEAD_BYTES as u32, resume)
    });
    if !written {
        return refuse(c"protect");
    }
    if !entry_swap(entry, INFO_STUB, &head, &STATE.info_patched, c"info_entry") {
        return false;
    }
    STATE.info_installed.set(true);
    true
}

/// The UI player faction's tail jump through the near page's stub to its wrapper; the jump's other two bytes stay
/// (fpres_ui_owner_install).
pub fn ui_owner_install() -> bool {
    if STATE.ui_owner_installed.is_set() {
        return true;
    }
    let Some(page) = slots_page() else {
        return false;
    };
    let base = c_api::pnat_base();
    let site = ui_player::proposed::site::FACTION_OF_PLAYER_ENTITY_OWNER_JUMP;
    let head = &site.original()[..JUMP_BYTES];
    if !c_api::pin_holds_in(base, &ui_player::proposed::pin::FACTION_OF_PLAYER_ENTITY)
        || !image::bytes_are_in(base, site.rva, head)
    {
        return refuse(c"ui_owner_pin");
    }
    let owner: Code = c_api::ui_owner_code();
    if !page.write(|code| code.jump(UI_OWNER_STUB, owner)) {
        return refuse(c"protect");
    }
    if !entry_swap(site.rva, UI_OWNER_STUB, head, &STATE.ui_owner_patched, c"ui_owner_entry") {
        return false;
    }
    STATE.ui_owner_installed.set(true);
    true
}

/// The UI hostility test's entry through the near page's stub to its wrapper, its first instruction on a
/// trampoline (fpres_hostile_install).
pub fn hostile_install() -> bool {
    if STATE.hostile_installed.is_set() {
        return true;
    }
    let Some(page) = slots_page() else {
        return false;
    };
    let base = c_api::pnat_base();
    let entry = ui_player::proposed::site::HOSTILE_TO_PLAYER_ENTRY;
    let head = &entry.original()[..JUMP_BYTES];
    if !c_api::pin_holds_in(base, &ui_player::proposed::pin::HOSTILE_TO_PLAYER)
        || !image::bytes_are_in(base, entry.rva, head)
    {
        return refuse(c"hostile_pin");
    }
    let resume = image::address_in(base, entry.rva).offset(JUMP_BYTES);
    let hostile: Code = c_api::hostile_code();
    let written = page.write(|code| {
        code.jump(HOSTILE_STUB, hostile)
            && code.copy(HOSTILE_TRAMPOLINE, head)
            && code.jump_back(HOSTILE_TRAMPOLINE + JUMP_BYTES as u32, resume)
    });
    if !written {
        return refuse(c"protect");
    }
    if !entry_swap(entry.rva, HOSTILE_STUB, head, &STATE.hostile_patched, c"hostile_entry") {
        return false;
    }
    STATE.hostile_installed.set(true);
    true
}

/// The relation answer's entry (GetRelationStatus3) through faction present's own page's stub to its wrapper, its
/// first instructions on a trampoline there: the slots' near page has no room left (fpres_target_install).
pub fn target_install() -> bool {
    if STATE.target_installed.is_set() {
        return true;
    }
    let Some(page) = c_api::own_code_page() else {
        return refuse(c"page");
    };
    let base = c_api::pnat_base();
    let entry = ui_player::proposed::site::RELATION_OF_COMPONENT_ENTRY;
    let head = &entry.original()[..TARGET_HEAD];
    if !c_api::pin_holds_in(base, &ui_player::proposed::pin::RELATION_OF_COMPONENT)
        || !image::bytes_are_in(base, entry.rva, head)
    {
        return refuse(c"target_pin");
    }
    let resume = image::address_in(base, entry.rva).offset(TARGET_HEAD);
    let target: Code = c_api::target_code();
    let written = page.write(|code| {
        code.jump(TARGET_STUB, target)
            && code.copy(TARGET_TRAMPOLINE, head)
            && code.jump_back(TARGET_TRAMPOLINE + TARGET_HEAD as u32, resume)
    });
    if !written {
        return refuse(c"protect");
    }
    let at = page.address_at(TARGET_STUB).expect("fpres_page stub");
    let patched = patch::jump_bytes(patch::rel32(image::address_in(base, entry.rva), at));
    STATE.target_patched.set(patched);
    if !patch::swap_block(base, entry.rva, &head[..JUMP_BYTES], &patched) {
        return refuse(c"target_entry");
    }
    STATE.target_installed.set(true);
    true
}
