//! What the C unit sees of interrupt origin while C code still reads it (tools/dev/rust_shell.py).
use x4::Address;
use x4::c::*;
use x4::data::{ai_director, exec_state};

use super::state::STATE;
use super::types::{Callsite, Origin};
use super::{origin_read, owned, pinned, prepare};

/// C's `address >= image && address < X4P(X4_RVA_IMAGE_END)`.
pub fn in_image(address: Address) -> bool {
    x4::image::contains(address.as_c())
}

x4::c_api! {
    module "determinism/scripts/interrupt_origin" prefix x4iorg;
    state {
        interrupt_origin_ready: c_int = STATE.ready;
        interrupt_callsites: [Callsite; 9] = STATE.callsites;
    }
    functions {
        fn interrupt_origin_owned() -> c_int = flag(owned());
        fn interrupt_origin_pinned() -> c_int = flag(pinned());
        fn interrupt_origin_prepare() -> c_int = flag(prepare());
        fn interrupt_origin_read(address: usize) -> Origin = origin_read(Address::new(address));
    }
    imports {
        fn ai_installed() -> c_int = "ai_installed";
        fn interrupt_installed() -> c_int = "interrupt_installed";
        fn ai_patched_word_low() -> u64 = "(uint64_t)ai_patched_word";
        fn ai_patched_word_high() -> u64 = "(uint64_t)(ai_patched_word >> 64)";
        fn ai_original_word_low() -> u64 = "(uint64_t)ai_original_word";
        fn ai_original_word_high() -> u64 = "(uint64_t)(ai_original_word >> 64)";
        fn interrupt_patched_word() -> u64 = "interrupt_patched_word";
        fn interrupt_original_word() -> u64 = "interrupt_original_word";
    }
    constants {
        AI_WORD = ai_director::site::MOVE_EXEC_STATE_RUN_CALL_WORD.rva;
        INTERRUPT_ENTRY = exec_state::function::RUN_RANGE.rva;
    }
    layouts {
        type interrupt_callsite = Callsite { caller: caller, call: call };
        type interrupt_origin = Origin { raw: raw, caller: caller, source: source };
    }
}
