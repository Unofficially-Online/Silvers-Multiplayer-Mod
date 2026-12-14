//! The two vtable entries: swapped in and out, and whether they are still ours.
use x4::{Address, image, patch};

use super::c_api;
use super::types::{CUE_HANDLER, CUE_SLOT, STACK_HANDLER, STACK_SLOT};

/// X4's pointer at `rva` from `expected` to `value`, the page writable for the swap only (C's script_rng_slot_swap).
pub fn slot_swap(rva: u32, expected: Address, value: Address) -> bool {
    patch::swap_entry(image::address(rva), expected, value)
}

/// The pointer at `rva` now (C's plain `*(void **)(X4P(rva))`).
pub fn slot_holds(rva: u32) -> usize {
    image::address(rva).load_plain::<usize>()
}

/// Every installed entry still points at our hook (C's script_rng_owned).
pub fn slots_owned() -> bool {
    !((c_api::cue_installed() != 0 && slot_holds(CUE_SLOT) != c_api::cue_event_address().value())
        || (c_api::stack_installed() != 0 && slot_holds(STACK_SLOT) != c_api::stack_event_address().value()))
}

/// Both installed entries back to X4's handlers (both always tried); each success clears its flag; whether both
/// are back (C's script_rng_unswap).
pub fn slots_unswap() -> bool {
    let cue = c_api::cue_installed() == 0
        || slot_swap(CUE_SLOT, c_api::cue_event_address(), image::address(CUE_HANDLER));
    if cue {
        c_api::set_cue_installed(0);
    }
    let stack = c_api::stack_installed() == 0
        || slot_swap(STACK_SLOT, c_api::stack_event_address(), image::address(STACK_HANDLER));
    if stack {
        c_api::set_stack_installed(0);
    }
    cue && stack
}
