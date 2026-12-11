//! The step function's entry aimed at our thunk and back: one 8-byte compare-and-swap of its first word (a jump to
//! the slot's dispatch; bytes 5..7 kept), the page writable for the swap, the code cache flushed.
use x4::data::exec_state;
use x4::{Address, image, patch, pin_ok};

use super::state::STATE;
use super::types::{DISPATCH_STEP, JUMP_BYTES, STEP_THUNK};

/// The step function's entry (C's X4P(INTERRUPT_STEP_ENTRY)).
fn step_entry() -> Address {
    image::address(exec_state::function::STEP.rva)
}

/// The entry's word from `expected` to `value` (C's interrupt_step_swap).
pub fn step_swap(expected: u64, value: u64) -> bool {
    patch::swap_code::<u64>(step_entry(), expected, value)
}

/// X4's word back when installed; whether the entry is X4's again (C's interrupt_step_restore).
pub fn step_restore() -> bool {
    if STATE.installed.get() == 0 {
        return true;
    }
    let restored = step_swap(STATE.patched_word.get(), STATE.original_word.get());
    STATE.restored.set(i32::from(restored));
    if restored {
        STATE.installed.set(0);
    }
    restored
}

/// Aim the step function at the thunk: needs the pin, a 32-bit reach and the slot (C's interrupt_step_install).
pub fn step_install() -> bool {
    if !pin_ok(&exec_state::proposed::pin::STEP_WHOLE) {
        return false;
    }
    let entry = step_entry();
    // C's `thunk + 928`: the slot's dispatch jump, 32 bytes into the slot (no page yet: out of reach).
    let Some(code) = STEP_THUNK.code() else { return false };
    let distance = patch::rel32(entry, code.address().offset(DISPATCH_STEP as usize));
    if i32::try_from(distance).is_err() {
        return false;
    }
    if !STEP_THUNK.ready() {
        return false;
    }
    let original = entry.load_plain::<u64>();
    let mut bytes = original.to_le_bytes();
    bytes[..JUMP_BYTES].copy_from_slice(&patch::jump_bytes(distance));
    let patched = u64::from_le_bytes(bytes);
    STATE.original_word.set(original);
    STATE.patched_word.set(patched);
    if !step_swap(original, patched) {
        return false;
    }
    STATE.installed.set(1);
    true
}
