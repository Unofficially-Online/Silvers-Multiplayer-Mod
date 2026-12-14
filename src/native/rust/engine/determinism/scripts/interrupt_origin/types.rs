//! The known run-range call sites and what a caller address resolved to (C: interrupt_callsite, interrupt_origin).
use x4::data::{ai_director, ai_script_context, exec_state, include_interrupt_actions_action};

/// x86's opcode of a near call with a 32-bit displacement.
const CALL_REL32: u8 = 0xe8;

/// One known direct call of the run-range entry: its return address (a 9.00 RVA) and the call's five bytes.
#[repr(C)]
#[derive(Clone, Copy, PartialEq, Eq)]
pub struct Callsite {
    /// The call's return address (the RVA after the call).
    pub caller: u32,
    /// The call instruction: the opcode, then the displacement to the run-range entry.
    pub call: [u8; 5],
    /// C's tail padding.
    pub pad: [u8; 3],
}

impl Callsite {
    /// The call site returning to `caller`, with the bytes a call from there to the run-range entry has.
    const fn returning_to(caller: u32) -> Callsite {
        let displacement = exec_state::function::RUN_RANGE.rva.wrapping_sub(caller).to_le_bytes();
        Callsite {
            caller,
            call: [CALL_REL32, displacement[0], displacement[1], displacement[2], displacement[3]],
            pad: [0; 3],
        }
    }
}

/// The nine direct calls of the run-range entry whose callers are portable, in C's table order.
pub const CALLSITES: [Callsite; 9] = [
    Callsite::returning_to(ai_script_context::rva::RAISE_ORDER_PARAM_EVENT_RUN_RANGE_RETURN),
    Callsite::returning_to(ai_script_context::rva::SETUP_CALL_STACK_PATCH_RUN_RANGE_RETURN),
    Callsite::returning_to(ai_script_context::rva::SETUP_CALL_STACK_INIT_RUN_RANGE_RETURN),
    Callsite::returning_to(ai_director::rva::APPLY_PATCHES_TO_CONTEXTS_RUN_RANGE_RETURN),
    Callsite::returning_to(ai_director::rva::MOVE_INTERRUPT_HANDLER_RUN_RANGE_RETURN),
    Callsite::returning_to(ai_director::rva::MOVE_BLOCKING_INTERRUPT_RUN_RANGE_RETURN),
    Callsite::returning_to(ai_director::rva::MOVE_ATTENTION_CHANGE_RUN_RANGE_RETURN),
    Callsite::returning_to(ai_director::rva::ABORT_CONTEXT_STACK_RUN_RANGE_RETURN),
    Callsite::returning_to(include_interrupt_actions_action::rva::EXECUTE_RUN_RANGE_RETURN),
];

x4::c_enum! {
    /// How a caller address was told.
    pub Source: u32 {
        /// A known call site, verified: its portable caller is given.
        VERIFIED = 1,
        /// An image address that is none of the known sites.
        UNKNOWN_IMAGE_CALL = 2,
        /// Outside the image or unverified; never one of our adapters.
        OUTSIDE = 3,
        /// A known site whose bytes or ownership did not verify.
        UNVERIFIED_SITE = 4,
    }
}

/// What a caller address resolved to (C's interrupt_origin, returned by value).
#[repr(C)]
#[derive(Clone, Copy, PartialEq, Eq)]
pub struct Origin {
    /// The address's 9.00 RVA (0 outside the image).
    pub raw: u64,
    /// The portable caller (a known site's RVA), 0 when not verified.
    pub caller: u64,
    /// How it was told.
    pub source: Source,
    /// C's tail padding.
    pub pad: [u8; 4],
}
