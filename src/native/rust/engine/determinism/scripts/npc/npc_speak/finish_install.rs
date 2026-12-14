//! OnSpeakFinished through our thunk, and its patch: one 8-byte compare-and-swap of its first word (a jump to the
//! slot's dispatch, bytes 5..7 kept), the page writable for the swap, the code cache flushed.
use x4::c::Opaque;
use x4::data::entity_speak_data;
use x4::{Address, image, patch, pin_ok};

use super::c_api;
use super::finish_observe::finish_observe;
use super::speak_enter::caller_rva;
use super::state::STATE;
use super::types::{DISPATCH_STEP, FINISH_THUNK, FinishFn, JUMP_BYTES};

/// OnSpeakFinished of `object`, entered from `back` (C's npc_finish_run).
pub fn finish_enter(object: Opaque, interrupted: u8, back: Address) {
    let original = FINISH_THUNK.original::<FinishFn>().expect("npc_finish thunk slot 1280");
    finish_observe(original, object, interrupted, c_api::interrupt_rng(), caller_rva(back));
}

/// OnSpeakFinished in the image.
fn entry() -> Address {
    image::address(entity_speak_data::function::ON_SPEAK_FINISHED.rva)
}

/// The entry's word from `expected` to `value` (C's npc_finish_swap).
pub fn finish_swap(expected: u64, value: u64) -> bool {
    patch::swap_code::<u64>(entry(), expected, value)
}

/// X4's word back when installed; whether the entry is X4's again (C's npc_finish_restore).
pub fn finish_restore() -> bool {
    if STATE.finish.installed.get() == 0 {
        return true;
    }
    let restored = finish_swap(STATE.finish.patched_word.get(), STATE.finish.original_word.get());
    STATE.finish.restored.set(i32::from(restored));
    if restored {
        STATE.finish.installed.set(0);
    }
    restored
}

/// Aim OnSpeakFinished at the thunk: after the request entry's, its pin, a 32-bit reach and the slot (C's
/// npc_finish_install).
pub fn finish_install() -> bool {
    if STATE.enqueue.installed.get() == 0
        || !pin_ok(&entity_speak_data::proposed::pin::ON_SPEAK_FINISHED_WHOLE)
    {
        return false;
    }
    // C's `thunk + 1312`: the slot's dispatch jump, 32 bytes into the slot (no page yet: out of reach).
    let Some(code) = FINISH_THUNK.code() else { return false };
    let distance = patch::rel32(entry(), code.address().offset(DISPATCH_STEP as usize));
    if i32::try_from(distance).is_err() {
        return false;
    }
    if !FINISH_THUNK.ready() {
        return false;
    }
    let original = entry().load_plain::<u64>();
    let mut bytes = original.to_le_bytes();
    bytes[..JUMP_BYTES].copy_from_slice(&patch::jump_bytes(distance));
    let patched = u64::from_le_bytes(bytes);
    STATE.finish.original_word.set(original);
    STATE.finish.patched_word.set(patched);
    if !finish_swap(original, patched) {
        return false;
    }
    STATE.finish.installed.set(1);
    true
}
