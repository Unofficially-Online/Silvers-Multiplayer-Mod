//! What the C unit sees of the request entry while its neighbours are C (tools/dev/rust_shell.py): the
//! dispatch X4's entry reaches through the thunk's slot (under its C name: thunk_emit.h's recipe and the
//! tests take its address) and the swap; the owner flag the pilot inputs write, their entry and X4's own
//! entry through the trampoline slot. The entry's facts, X4's function type, the flag and the pilot inputs'
//! declaration stay C in both builds (request_entry/types.h, request_entry/c_shared.h).
use x4::Address;
use x4::c::*;
use x4::data::velocity_controller::function::REQUEST;

use super::{entry_dispatch, entry_swap};

/// The trampoline slot: X4's entry through its copied prologue (C's REQUEST_TRAMPOLINE).
pub const TRAMPOLINE: u32 = 2496;
/// The dispatch slot X4's patched entry jumps to (C's REQUEST_DISPATCH).
pub const DISPATCH: u32 = 2528;

/// The pilot inputs own the entry (C's InterlockedCompareExchange(&pilot_entry_owner, 0, 0)).
pub fn entry_owned() -> bool {
    entry_owned_c() != 0
}

x4::c_api! {
    module "players/input/request_entry" prefix x4preq;
    functions {
        #[return_address] fn request_dispatch(object: Opaque, value: f64, axis: c_int, epsilon: f64,
                                              ret: Address) -> usize =
            entry_dispatch::dispatch(object, value, axis, epsilon, ret);
        fn request_swap(expected: u64, value: u64) -> c_int = flag(entry_swap::swap(expected, value));
    }
    imports {
        fn entry_owned_c() -> c_int = "InterlockedCompareExchange(&pilot_entry_owner, 0, 0) != 0";
        fn pilot_request(object: Opaque, value: f64, axis: c_int, epsilon: f64, caller: usize) -> usize =
            "pilot_request((request_fn)(thunk + REQUEST_TRAMPOLINE), object, value, axis, epsilon, caller)";
        fn x4_request(object: Opaque, value: f64, axis: c_int, epsilon: f64) -> usize =
            "((request_fn)(thunk + REQUEST_TRAMPOLINE))(object, value, axis, epsilon)";
    }
    constants {
        REQUEST_RVA = REQUEST.rva;
        REQUEST_TRAMPOLINE = TRAMPOLINE;
        REQUEST_DISPATCH = DISPATCH;
    }
}
