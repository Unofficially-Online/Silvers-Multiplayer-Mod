//! SpeakNextLine's entry aimed at our thunk and back: one 8-byte compare-and-swap of its first word (a jump to the
//! slot's dispatch, two nops, its eighth byte kept), the page writable for the swap, the code cache flushed.
use x4::data::entity_speak_data;
use x4::{image, patch, pin_ok};

use super::c_api;
use super::state::STATE;
use super::types::{DISPATCH_STEP, JUMP_BYTES, NOP, SPEAK_THUNK};

/// The entry's word from `expected` to `value` (C's npc_speak_swap).
pub fn speak_swap(expected: u64, value: u64) -> bool {
    patch::swap_code::<u64>(image::address(entity_speak_data::function::SPEAK_NEXT_LINE.rva), expected, value)
}

/// X4's word back when installed; whether the entry is X4's again (C's npc_speak_restore).
pub fn speak_restore() -> bool {
    if STATE.speak.installed.get() == 0 {
        return true;
    }
    let restored = speak_swap(STATE.speak.patched_word.get(), STATE.speak.original_word.get());
    STATE.speak.restored.set(i32::from(restored));
    if restored {
        STATE.speak.installed.set(0);
    }
    restored
}

/// Aim SpeakNextLine at the thunk: needs the world identities, both pins, a 32-bit reach and the slot (C's
/// npc_speak_install).
pub fn speak_install() -> bool {
    if c_api::world_identity_installed() == 0
        || !pin_ok(&entity_speak_data::proposed::pin::SPEAK_NEXT_LINE_WHOLE)
        || !pin_ok(&entity_speak_data::proposed::pin::TICK_WHOLE)
    {
        return false;
    }
    let entry = image::address(entity_speak_data::function::SPEAK_NEXT_LINE.rva);
    // C's `thunk + 1184`: the slot's dispatch jump, 32 bytes into the slot (no page yet: out of reach).
    let Some(code) = SPEAK_THUNK.code() else { return false };
    let distance = patch::rel32(entry, code.address().offset(DISPATCH_STEP as usize));
    if i32::try_from(distance).is_err() {
        return false;
    }
    if !SPEAK_THUNK.ready() {
        return false;
    }
    let original = entry.load_plain::<u64>();
    let mut bytes = original.to_le_bytes();
    bytes[..JUMP_BYTES].copy_from_slice(&patch::jump_bytes(distance));
    bytes[JUMP_BYTES] = NOP;
    bytes[JUMP_BYTES + 1] = NOP;
    let patched = u64::from_le_bytes(bytes);
    STATE.speak.original_word.set(original);
    STATE.speak.patched_word.set(patched);
    if !speak_swap(original, patched) {
        return false;
    }
    STATE.speak.installed.set(1);
    true
}
