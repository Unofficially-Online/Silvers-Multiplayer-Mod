//! Whether our AI and interrupt patches still hold, and whether every function the call sites sit in is X4's
//! studied code (C: interrupt_origin_owned, interrupt_origin_pinned, interrupt_origin_prepare).
use super::c_api;
use super::state::STATE;
use x4::data::{ai_director, ai_script_context, exec_state, include_interrupt_actions_action};
use x4::image;

/// Bytes of the run-range entry's copy that our interrupt patch replaces at its start.
const INTERRUPT_WORD_BYTES: usize = 8;
/// Bytes of a call instruction (opcode and displacement).
const CALL_BYTES: usize = 5;
/// Bytes of AIDirector::Move's pinned copy.
const MOVE_BYTES: usize = ai_director::function::MOVE.size as usize;
/// Bytes of the run-range entry's pinned copy.
const RUN_RANGE_BYTES: usize = exec_state::function::RUN_RANGE.size as usize;
/// Where our AI patch word sits in Move's copy.
const AI_WORD_IN_MOVE: usize =
    (ai_director::site::MOVE_EXEC_STATE_RUN_CALL_WORD.rva - ai_director::function::MOVE.rva) as usize;

/// The five bytes before a return address in the running image (the call that returns there).
pub fn call_before(caller: u32) -> Option<[u8; CALL_BYTES]> {
    image::address(caller).offset(CALL_BYTES.wrapping_neg()).read::<[u8; CALL_BYTES]>()
}

/// Our AI patch and our interrupt patch are installed and still hold their words in X4's code.
pub fn owned() -> bool {
    c_api::ai_installed() != 0
        && c_api::interrupt_installed() != 0
        && image::address(ai_director::site::MOVE_EXEC_STATE_RUN_CALL_WORD.rva).read::<[u64; 2]>()
            == Some([c_api::ai_patched_word_low(), c_api::ai_patched_word_high()])
        && image::address(exec_state::function::RUN_RANGE.rva).read::<u64>()
            == Some(c_api::interrupt_patched_word())
}

/// Our patches hold, the functions holding the nine calls match their pins (our two words undone in the copies),
/// every call's bytes are there, and the patches still hold after all that.
pub fn pinned() -> bool {
    let mut director = [0u8; MOVE_BYTES];
    let mut irq = [0u8; RUN_RANGE_BYTES];
    if !owned()
        || !image::address(ai_director::function::MOVE.rva).read_into(&mut director)
        || !image::address(exec_state::function::RUN_RANGE.rva).read_into(&mut irq)
    {
        return false;
    }
    // Only exact patches this gate owns may be undone for hashing.
    let ai_original = [c_api::ai_original_word_low(), c_api::ai_original_word_high()];
    director[AI_WORD_IN_MOVE..AI_WORD_IN_MOVE + 8].copy_from_slice(&ai_original[0].to_le_bytes());
    director[AI_WORD_IN_MOVE + 8..AI_WORD_IN_MOVE + 16].copy_from_slice(&ai_original[1].to_le_bytes());
    irq[..INTERRUPT_WORD_BYTES].copy_from_slice(&c_api::interrupt_original_word().to_le_bytes());
    if !x4::mem::hash_ok(&director, ai_director::function::MOVE.sha())
        || !x4::mem::hash_ok(&irq, exec_state::function::RUN_RANGE.sha())
        || !x4::pin_ok(&ai_script_context::function::RAISE_ORDER_PARAM_EVENT)
        || !x4::pin_ok(&ai_script_context::function::SETUP_CALL_STACK)
        || !x4::pin_ok(&ai_director::proposed::pin::APPLY_PATCHES_TO_CONTEXTS_WHOLE)
        || !x4::pin_ok(&ai_director::function::ABORT_CONTEXT_STACK)
        || !x4::pin_ok(&include_interrupt_actions_action::function::EXECUTE)
    {
        return false;
    }
    for site in STATE.callsites.get() {
        if call_before(site.caller) != Some(site.call) {
            return false;
        }
    }
    owned()
}

/// After the AI and interrupt hooks are installed: turn the portable callers on when everything verifies.
pub fn prepare() -> bool {
    let ready = pinned();
    STATE.ready.set(ready);
    ready
}
