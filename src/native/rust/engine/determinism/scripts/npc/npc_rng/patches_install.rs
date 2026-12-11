//! ExecState_Run's entry in and out: its first 8 bytes become a jump to the slot's dispatch (one 8-byte
//! compare-and-swap, the code cache flushed), checked against the whole function as X4 shipped it with nested
//! action's word put back; X4's word back at the stop (C's npc_exec_swap, npc_exec_restore, npc_exec_install).
use x4::data::exec_state;
use x4::{Address, image, mem, patch};

use super::c_api;
use super::state::STATE;
use super::types::{DISPATCH_STEP, JUMP_BYTES, NESTED_WORD_BYTES, OPTION_NPC_DIAG, RUN_BYTES, RUN_THUNK};

/// ExecState_Run's entry in the running image (C's X4P(NPC_EXEC_ENTRY)).
fn entry_address() -> Address {
    image::address(exec_state::function::RUN.rva)
}

/// The entry's word from `expected` to `value`; true when it held `expected` (C's npc_exec_swap).
pub fn swap(expected: u64, value: u64) -> bool {
    patch::swap_code::<u64>(entry_address(), expected, value)
}

/// X4's word back when ours is installed; the provenance observer off with it (C's npc_exec_restore).
pub fn restore() -> bool {
    if STATE.installed.get() == 0 {
        return true;
    }
    let restored = swap(STATE.patched_word.get(), STATE.original_word.get());
    STATE.restored.set(i32::from(restored));
    if restored {
        STATE.installed.set(0);
        c_api::set_provenance_enabled(0);
    }
    restored
}

/// The function as X4 shipped it matches its pin: its bytes read now, nested action's installed word replaced by
/// X4's (refused when nested action is not installed or its word changed).
fn run_pinned() -> bool {
    if c_api::nested_installed() == 0 || !c_api::nested_word_ours() {
        return false;
    }
    let Some(mut original) = entry_address().read::<[u8; RUN_BYTES]>() else { return false };
    let at = (exec_state::proposed::site::RUN_ACTION_CALL_SITE.rva - exec_state::function::RUN.rva) as usize;
    original[at..at + NESTED_WORD_BYTES].copy_from_slice(&c_api::nested_original());
    mem::hash_ok(&original, exec_state::function::RUN.sha())
}

/// The entry aimed at the slot's dispatch when the provenance pins hold (diagnostics on), the function is X4's
/// and the slot is ready and in reach; the provenance observer follows the diagnostics bit (C's npc_exec_install).
pub fn install() -> bool {
    let diag = c_api::boot_options() & OPTION_NPC_DIAG != 0;
    if diag && !c_api::provenance_pinned() {
        return false;
    }
    if !run_pinned() {
        return false;
    }
    let entry = entry_address();
    // C's `thunk + 1120` (no page yet: out of reach).
    let Some(code) = RUN_THUNK.code() else { return false };
    let distance = patch::rel32(entry, code.address().offset(DISPATCH_STEP));
    if i32::try_from(distance).is_err() {
        return false;
    }
    if !RUN_THUNK.ready() {
        return false;
    }
    let original = entry.load_plain::<u64>();
    let mut bytes = original.to_le_bytes();
    bytes[..JUMP_BYTES].copy_from_slice(&patch::jump_bytes(distance));
    let patched = u64::from_le_bytes(bytes);
    STATE.original_word.set(original);
    STATE.patched_word.set(patched);
    if !swap(original, patched) {
        return false;
    }
    STATE.installed.set(1);
    c_api::set_provenance_enabled(i32::from(diag));
    true
}
