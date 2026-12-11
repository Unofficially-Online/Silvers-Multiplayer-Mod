//! WaitAction's Reattach entry: its first 8 bytes swapped by one compare-and-swap (ai_wait_rng's kept C part
//! writes the jump, this module swaps it and puts X4's word back at the stop), and the hooked call X4 makes
//! through the thunk stub (C's world_wait_swap, world_wait_restore, world_wait_restore_call).
use x4::c::Opaque;
use x4::data::wait_action;
use x4::{Address, image, patch};

use super::c_api;
use super::types::STUB_AT;

/// Bytes of the entry word the swap changes.
const ENTRY_WORD_BYTES: usize = 8;

/// The Reattach entry in the running image (C's X4P(WORLD_WAIT_ENTRY)).
pub fn entry() -> Address {
    image::address(wait_action::function::REATTACH.rva)
}

/// The entry's first 8 bytes from `expected` to `value` (protection raised, one CAS, protection back, flush);
/// true when the entry held `expected` (C's world_wait_swap).
pub fn swap(expected: u64, value: u64) -> bool {
    let entry = entry();
    let Some(old) = patch::protect_code(entry, ENTRY_WORD_BYTES, patch::PAGE_EXECUTE_READWRITE) else {
        return false;
    };
    let actual = entry.compare_exchange_u64(expected, value);
    // C ignores the answer of the protection's way back.
    let _ = patch::protect_code(entry, ENTRY_WORD_BYTES, old);
    patch::flush_code(entry, ENTRY_WORD_BYTES);
    actual == expected
}

/// At the stop (gate.c, before ai_wait_restore): under the lock, restoring from now on; X4's word back when ours
/// is installed, `installed` cleared only when the swap found ours (C's world_wait_restore).
pub fn restore() {
    c_api::lock();
    c_api::set_restoring(1);
    if c_api::installed() != 0 && swap(c_api::patched(), c_api::original()) {
        c_api::set_installed(0);
    }
    c_api::unlock();
}

/// X4's Reattach of a saved Wait through the stub's jump: ai_wait_rng keys it and calls X4's function once
/// through the stub's start (C's world_wait_restore_call; `ret` is X4's return address).
pub fn restore_call(wait: Opaque, exec: Opaque, value: Opaque, ret: Address) -> u8 {
    c_api::ai_wait_call(c_api::thunk_page().offset(STUB_AT), wait, exec, value, ret.value())
}
