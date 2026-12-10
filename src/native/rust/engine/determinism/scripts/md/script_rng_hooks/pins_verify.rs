//! The layout pins the scopes rely on, and the two handlers unpatched: the cue-name layout, Cue_CreateInstance
//! (vtable, +0x160 parent), the AIScriptContext constructor (vtable, +0xd8 script, +0x120 entity), the call-stack
//! context setup (vtable, +0xc8 owner); with the MD bit the cue's handler, Cue_CheckConditions and the cue's entry
//! still X4's; with the AI bit the call stack's handler and its entry still X4's.
use x4::data::{ai_call_stack_context, ai_script_context, cue};
use x4::{image, pin_ok};

use super::c_api;
use super::slots_swap::slot_holds;
use super::types::{CUE_HANDLER, CUE_SLOT, MASK_AI, MASK_MD, STACK_HANDLER, STACK_SLOT};

/// Every pin of `mask`'s kinds holds, checked in the C's order (C's script_rng_pinned).
pub fn pins_verify(mask: u32) -> bool {
    c_api::npc_layout_pinned() != 0
        && pin_ok(&cue::proposed::pin::CREATE_INSTANCE_WHOLE)
        && pin_ok(&ai_script_context::pin::CONSTRUCT)
        && pin_ok(&ai_script_context::function::SETUP_CALL_STACK)
        && (mask & MASK_MD == 0
            || (pin_ok(&cue::proposed::pin::HANDLE_SCRIPT_EVENT_WHOLE)
                && pin_ok(&cue::function::CHECK_CONDITIONS)
                && slot_holds(CUE_SLOT) == image::address(CUE_HANDLER).value()))
        && (mask & MASK_AI == 0
            || (pin_ok(&ai_call_stack_context::proposed::pin::HANDLE_SCRIPT_EVENT_WHOLE)
                && slot_holds(STACK_SLOT) == image::address(STACK_HANDLER).value()))
}
