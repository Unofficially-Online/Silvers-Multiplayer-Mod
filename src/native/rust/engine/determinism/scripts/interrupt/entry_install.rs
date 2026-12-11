//! The two hooks in and out: the run-range entry's first word (a jump to the slot's dispatch and two nops, one
//! 8-byte compare-and-swap, the code cache flushed) and AIScriptContext's event vtable entry (one pointer swap);
//! then the parts' hooks in C's order, all of them restored on any failure.
use x4::data::{ai_script_context, exec_state};
use x4::{Address, image, os, patch, pin_ok};

use super::c_api;
use super::state::STATE;
use super::types::{
    DISPATCH_STEP, FIXED_TICK_DLL, HOOKS_DLL, JUMP_BYTES, NOP, OPTION_NPC_DEADLINE, OPTION_NPC_DIAG,
    OPTIONS_NPC_EXEC, RUN_THUNK,
};

/// The run-range entry (C's X4P(INTERRUPT_ENTRY)).
fn run_entry() -> Address {
    image::address(exec_state::function::RUN_RANGE.rva)
}

/// X4's event handler (C's X4P(INTERRUPT_EVENT_HANDLER)).
fn event_handler() -> Address {
    image::address(ai_script_context::function::HANDLE_SCRIPT_EVENT.rva)
}

/// The vtable entry naming the event handler (C's X4P(INTERRUPT_EVENT_ENTRY)).
fn event_entry() -> Address {
    image::address(ai_script_context::site::VTABLE_HANDLE_SCRIPT_EVENT_ENTRY.rva)
}

/// The run-range entry's word from `expected` to `value` (C's interrupt_swap).
pub fn entry_swap(expected: u64, value: u64) -> bool {
    patch::swap_code::<u64>(run_entry(), expected, value)
}

/// The event vtable entry from `expected` to `value`, the page writable for the swap only (C's
/// interrupt_event_swap).
pub fn event_swap(expected: Address, value: Address) -> bool {
    patch::swap_entry(event_entry(), expected, value)
}

/// The parts' hooks, then our two, back to X4's (every restore is tried; each success of ours clears its flag);
/// restored when all ten are back (C's interrupt_restore).
pub fn restore() {
    let deadline = c_api::npc_deadline_restore() != 0;
    let ready = c_api::npc_ready_restore() != 0;
    let finish = c_api::npc_finish_restore() != 0;
    let enqueue = c_api::npc_enqueue_restore() != 0;
    let speak = c_api::npc_speak_restore() != 0;
    let exec = c_api::npc_exec_restore() != 0;
    let nested = c_api::nested_action_restore() != 0;
    let step = c_api::interrupt_step_restore() != 0;
    let entry = STATE.installed.get() == 0 || entry_swap(STATE.patched_word.get(), STATE.original_word.get());
    let slot = STATE.event_installed.get() == 0 || event_swap(c_api::event_hook_address(), event_handler());
    if entry {
        STATE.installed.set(0);
    }
    if slot {
        STATE.event_installed.set(0);
    }
    let all = entry && slot && step && nested && exec && speak && enqueue && finish && ready && deadline;
    STATE.restored.set(i32::from(all));
}

/// Our two hooks, then the parts' hooks the boot options ask for; any failure after the first swap restores
/// everything; `seed` becomes the keyed flag (C's interrupt_install).
pub fn install(seed: i32) -> bool {
    if c_api::boot_mode() == 0
        || c_api::ai_installed() == 0
        || os::module_loaded(&FIXED_TICK_DLL)
        || os::module_loaded(&HOOKS_DLL)
        || !pin_ok(&exec_state::proposed::pin::RUN_RANGE_HEAD)
        || !pin_ok(&ai_script_context::proposed::pin::HANDLE_SCRIPT_EVENT_WHOLE)
        || event_entry().load_plain::<usize>() != event_handler().value()
    {
        return false;
    }
    let entry = run_entry();
    // C's `thunk + 832`: the slot's dispatch jump, 32 bytes into the slot (no page yet: out of reach).
    let Some(code) = RUN_THUNK.code() else { return false };
    let distance = patch::rel32(entry, code.address().offset(DISPATCH_STEP as usize));
    if i32::try_from(distance).is_err() {
        return false;
    }
    if !RUN_THUNK.ready() {
        return false;
    }
    let original = entry.load_plain::<u64>();
    let mut bytes = original.to_le_bytes();
    bytes[..JUMP_BYTES].copy_from_slice(&patch::jump_bytes(distance));
    bytes[JUMP_BYTES] = NOP;
    bytes[JUMP_BYTES + 1] = NOP;
    let patched = u64::from_le_bytes(bytes);
    STATE.original_word.set(original);
    STATE.patched_word.set(patched);
    if !entry_swap(original, patched) {
        return false;
    }
    STATE.installed.set(1);
    if !event_swap(event_handler(), c_api::event_hook_address()) {
        restore();
        return false;
    }
    STATE.event_installed.set(1);
    if !parts_install() {
        restore();
        return false;
    }
    STATE.seeded.set(seed);
    true
}

/// The parts' hooks in C's order, each only when its boot option asks; false at the first that fails.
fn parts_install() -> bool {
    let options = c_api::boot_options();
    let diag = options & OPTION_NPC_DIAG != 0;
    let deadline = options & OPTION_NPC_DEADLINE != 0;
    c_api::interrupt_step_install() != 0
        && c_api::nested_action_install() != 0
        && (options & OPTIONS_NPC_EXEC == 0 || c_api::npc_exec_install() != 0)
        && (!diag || c_api::npc_speak_install() != 0)
        && (!diag || c_api::npc_enqueue_install() != 0)
        && (!diag || c_api::npc_finish_install() != 0)
        && (!deadline || c_api::npc_ready_install() != 0)
        && (!deadline || c_api::npc_deadline_install() != 0)
}
