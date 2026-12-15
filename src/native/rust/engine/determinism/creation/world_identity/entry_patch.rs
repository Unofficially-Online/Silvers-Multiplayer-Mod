//! The jump at X4's import entry (boot option bit 46; a failure stops with 71) and X4's entry back at the
//! stop. The table is allocated at the install and stays allocated after the stop: Lua may ask after it, and
//! a callback in flight still uses it.
use x4::data::save_import;
use x4::{Address, image, patch, pin_ok};

use super::import_observe::ORIGINAL_SLOT;
use super::state::{INSTALLED, ORIGINAL_WORD, PATCHED_WORD, RESTORED, TABLE};
use super::types::{DISPATCH_OFFSET, JUMP_LENGTH, JUMP_OPCODE, ORIGINAL_SLOT_OFFSET, Table};

/// X4's import entry (C's X4P(WORLD_IDENTITY_ENTRY)).
fn entry() -> Address {
    image::address(save_import::proposed::function::COMPONENT_ID.rva)
}

/// The entry's first 8 bytes from `expected` to `value` (C's world_identity_swap: VirtualProtect, one
/// interlocked compare-and-swap, the protection back, the instruction cache flushed).
pub fn swap(expected: u64, value: u64) -> bool {
    patch::swap_code::<u64>(entry(), expected, value)
}

/// X4's entry back (C's world_identity_restore).
pub fn restore() {
    if !INSTALLED.is_set() {
        return;
    }
    let restored = swap(PATCHED_WORD.get(), ORIGINAL_WORD.get());
    RESTORED.set(restored);
    if restored {
        INSTALLED.set(false);
    }
}

/// Pin X4's entry (160 bytes), allocate the table, aim the entry at the thunk's dispatch jump (C's
/// world_identity_install).
pub fn install() -> bool {
    if !pin_ok(&save_import::proposed::function::COMPONENT_ID) {
        return false;
    }
    // C's `thunk + 976`: the slot's dispatch jump (the offset alone while the page does not exist).
    let slot = ORIGINAL_SLOT.code().map_or(ORIGINAL_SLOT_OFFSET as usize, |code| code.address().value());
    let dispatch = slot.wrapping_add(DISPATCH_OFFSET);
    let distance = (dispatch as i64).wrapping_sub(entry().value().wrapping_add(JUMP_LENGTH) as i64);
    if distance < i64::from(i32::MIN) || distance > i64::from(i32::MAX) {
        return false;
    }
    TABLE.set(Table::allocate());
    if TABLE.get().is_none() {
        return false;
    }
    crate::diagnostics::mem_count::buffer(&TABLE);
    if !ORIGINAL_SLOT.ready() {
        return false;
    }
    let original: u64 = entry().load_plain();
    ORIGINAL_WORD.set(original);
    let mut patched = original.to_le_bytes();
    patched[0] = JUMP_OPCODE;
    patched[1..JUMP_LENGTH].copy_from_slice(&(distance as i32).to_le_bytes());
    let patched = u64::from_le_bytes(patched);
    PATCHED_WORD.set(patched);
    if !swap(original, patched) {
        return false;
    }
    INSTALLED.set(true);
    true
}
