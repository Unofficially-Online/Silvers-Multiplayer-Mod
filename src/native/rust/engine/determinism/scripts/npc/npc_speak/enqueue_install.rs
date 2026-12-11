//! The speech request entry through our thunk, and its patch: one 8-byte compare-and-swap of its first word (a
//! jump to the slot's dispatch, bytes 5..7 kept), the page writable for the swap, the code cache flushed.
use x4::data::{entity_speak_data, speak_action};
use x4::{Address, image, patch, pin_ok};

use super::c_api;
use super::enqueue_observe::{EnqueueCall, enqueue_observe};
use super::state::STATE;
use super::types::{DISPATCH_STEP, ENQUEUE_THUNK, EnqueueFn, JUMP_BYTES};

/// X4's call of the request entry (C's npc_enqueue_run): speech_local's note of the speaker first, then the
/// observer with X4's entry through the slot's copied prologue.
pub fn enqueue_enter(call: &EnqueueCall) -> u8 {
    c_api::spl_queue_note(call.object);
    let original = ENQUEUE_THUNK.original::<EnqueueFn>().expect("npc_enqueue thunk slot 1216");
    enqueue_observe(original, call, c_api::interrupt_rng())
}

/// The request entry in the image.
fn entry() -> Address {
    image::address(entity_speak_data::proposed::function::SPEAK.rva)
}

/// The entry's word from `expected` to `value` (C's npc_enqueue_swap).
pub fn enqueue_swap(expected: u64, value: u64) -> bool {
    patch::swap_code::<u64>(entry(), expected, value)
}

/// X4's word back when installed; whether the entry is X4's again (C's npc_enqueue_restore).
pub fn enqueue_restore() -> bool {
    if STATE.enqueue.installed.get() == 0 {
        return true;
    }
    let restored = enqueue_swap(STATE.enqueue.patched_word.get(), STATE.enqueue.original_word.get());
    STATE.enqueue.restored.set(i32::from(restored));
    if restored {
        STATE.enqueue.installed.set(0);
    }
    restored
}

/// Aim the request entry at the thunk: after SpeakNextLine's, both pins, a 32-bit reach and the slot (C's
/// npc_enqueue_install).
pub fn enqueue_install() -> bool {
    if STATE.speak.installed.get() == 0
        || !pin_ok(&entity_speak_data::proposed::pin::SPEAK_WHOLE)
        || !pin_ok(&speak_action::proposed::pin::EXECUTE_WHOLE)
    {
        return false;
    }
    // C's `thunk + 1248`: the slot's dispatch jump, 32 bytes into the slot (no page yet: out of reach).
    let Some(code) = ENQUEUE_THUNK.code() else { return false };
    let distance = patch::rel32(entry(), code.address().offset(DISPATCH_STEP as usize));
    if i32::try_from(distance).is_err() {
        return false;
    }
    if !ENQUEUE_THUNK.ready() {
        return false;
    }
    let original = entry().load_plain::<u64>();
    let mut bytes = original.to_le_bytes();
    bytes[..JUMP_BYTES].copy_from_slice(&patch::jump_bytes(distance));
    let patched = u64::from_le_bytes(bytes);
    STATE.enqueue.original_word.set(original);
    STATE.enqueue.patched_word.set(patched);
    if !enqueue_swap(original, patched) {
        return false;
    }
    STATE.enqueue.installed.set(1);
    true
}
