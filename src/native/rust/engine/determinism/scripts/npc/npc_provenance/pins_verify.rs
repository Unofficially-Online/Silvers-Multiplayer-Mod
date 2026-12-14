//! The pins of the code the rows describe: the cue's creation, conditions, actions, activation, cue events
//! and next check, the MD scheduler, the signal action, the event handler, the event record, the object
//! signal's event and its dispatch in the vtable, the AI script context and its call stack (C's
//! npc_provenance_pinned). npc_rng checks them once before it installs, with native_gate_npc_diag.
use core::ffi::CStr;

use x4::data::{
    ai_director, ai_script_context, cue, event_record, md_scheduler, object_signalled_event,
    script_event_handler, signal_cue_action,
};
use x4::facts::Function;
use x4::{image, mem, require};

use super::c_api;

/// A function pinned over more bytes than its fact names: the fact, the bytes and their SHA-256.
struct Pin {
    /// The function.
    function: &'static Function,
    /// Bytes from its start.
    size: u32,
    /// Their SHA-256 on 9.00.
    sha: &'static CStr,
}

/// The functions whose facts have no pin of these bytes, in C's order among the rest.
const RUN_ACTIONS: Pin = Pin {
    function: &cue::function::RUN_ACTIONS,
    size: 1514,
    sha: c"712156da1741677dc92f13fba5e861756cf6d7dc084992f0cdc79e4f3d653805",
};
/// See RUN_ACTIONS.
const ACTIVATE: Pin = Pin {
    function: &cue::function::ACTIVATE,
    size: 1087,
    sha: c"f790b20b409157ab3f6acf4b5dbcd7b6ac005df6e4627b1035f7f9584c108437",
};
/// See RUN_ACTIONS.
const SCHEDULE_NEXT_CHECK: Pin = Pin {
    function: &cue::function::SCHEDULE_NEXT_CHECK,
    size: 143,
    sha: c"3b55edbc3ac1c5c0291e0aec87b1081e756c0834940443650eec053ee4c8cea7",
};
/// See RUN_ACTIONS.
const SCHEDULE: Pin = Pin {
    function: &md_scheduler::function::SCHEDULE,
    size: 317,
    sha: c"76023adb28e78e57d244d98ad62d4b833e7eedcb0d7b0aae51b8dcf06f85550e",
};
/// See RUN_ACTIONS.
const SIGNAL_EXECUTE: Pin = Pin {
    function: &signal_cue_action::function::EXECUTE,
    size: 615,
    sha: c"bde93a061287442fbea87795c10b3f0be68d246372776caeb8c850dd012fc989",
};
/// See RUN_ACTIONS.
const HANDLER_CONSTRUCT: Pin = Pin {
    function: &script_event_handler::function::CONSTRUCT,
    size: 113,
    sha: c"802ab0758a5c93826e270bebed55ee45c50c9567f370faed8c6d582433a13e65",
};
/// See RUN_ACTIONS.
const RECORD_CLEAR: Pin = Pin {
    function: &event_record::function::CLEAR,
    size: 142,
    sha: c"1d710dec2d324f2c99327b1bcd6f4e4ede7116fbcad8077d883a9090bf2bda81",
};
/// See RUN_ACTIONS.
const SIGNAL_DISPATCH: Pin = Pin {
    function: &object_signalled_event::function::DISPATCH,
    size: 56,
    sha: c"e3fca8abd083a032a00ee00f73c6498d94c0ef11f8792b9950bf51c416c1244a",
};
/// See RUN_ACTIONS.
const ON_OBJECT_SIGNALLED: Pin = Pin {
    function: &script_event_handler::function::ON_OBJECT_SIGNALLED,
    size: 201,
    sha: c"0fc3e88ffa953d75812c8cbb58cc470eb9aa38e78ecfdfe4fdf2a9ed676808ba",
};

/// The pin's bytes in place hash as on 9.00.
fn pin_holds(pin: &Pin) -> bool {
    mem::hash_ok_at(pin.function.address(), pin.size, pin.sha)
}

/// Every pin holds and the object signal's vtable dispatches to its Dispatch.
pub fn pinned() -> bool {
    c_api::layout_pinned() != 0
        && require::pin_ok(&cue::proposed::pin::CREATE_INSTANCE_WHOLE)
        && require::pin_ok(&cue::function::CHECK_CONDITIONS)
        && pin_holds(&RUN_ACTIONS)
        && pin_holds(&ACTIVATE)
        && require::pin_ok(&cue::proposed::pin::RAISE_CUE_EVENT_WHOLE)
        && pin_holds(&SCHEDULE_NEXT_CHECK)
        && require::pin_ok(&md_scheduler::function::UPDATE)
        && pin_holds(&SCHEDULE)
        && pin_holds(&SIGNAL_EXECUTE)
        && pin_holds(&HANDLER_CONSTRUCT)
        && pin_holds(&RECORD_CLEAR)
        && require::pin_ok(&object_signalled_event::function::CONSTRUCT)
        && pin_holds(&SIGNAL_DISPATCH)
        && pin_holds(&ON_OBJECT_SIGNALLED)
        && require::pin_ok(&ai_script_context::pin::CONSTRUCT)
        && require::pin_ok(&ai_script_context::function::SETUP_CALL_STACK)
        && require::pin_ok(&ai_director::pin::MOVE_BLOCK_361)
        && image::address(object_signalled_event::proposed::rva::VTABLE_DISPATCH_ENTRY).load_plain::<usize>()
            == image::address(object_signalled_event::function::DISPATCH.rva).value()
}
