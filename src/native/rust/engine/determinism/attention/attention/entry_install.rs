//! X4's timer entry: its first 8 bytes become `jmp rel32` to the thunk slot's dispatch and a `nop`, swapped in and
//! out by one compare-and-swap (attention_install, attention_swap, attention_restore).
use core::ffi::CStr;

use x4::data::object::proposed::{pin, site};
use x4::{Address, gate, image, os, patch, pin_ok};

use super::state::STATE;
use super::types::{ENTRY_WORD_BYTES, JUMP_REL32, NOP, TIMER_SLOT};

/// A foreign fixed-tick DLL that owns X4's timing: with it loaded the hook stays out.
const FOREIGN_MODULE: &CStr = c"x4lan_fixedtick_64.dll";

/// The timer entry in the running image (C's X4P(ATTENTION_ENTRY)).
fn entry() -> Address {
    image::address(site::REFRESH_ATTENTION_ENTRY_SITE.rva)
}

/// Swap the entry's first 8 bytes from `expected` to `value` (protection raised, one CAS, protection back, flush);
/// true when the entry held `expected`.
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

/// Install at boot: a snapshot boot, no fixed-tick DLL, the entry pinned, the dispatch within a rel32, the slot
/// ready with its unwind entry, then the swap. `seed` and `initial` are the boot options (C's ints, kept as given).
pub fn install(seed: i32, initial: i32) -> bool {
    if gate::boot_mode() == 0 || os::module_loaded_c(FOREIGN_MODULE) || !pin_ok(&pin::REFRESH_ATTENTION) {
        return false;
    }
    let entry = entry();
    // No thunk page: C's distance from a null page fails its range check; no dispatch is the same refusal.
    let Some(dispatch) = TIMER_SLOT.dispatch() else {
        return false;
    };
    let Ok(rel) = i32::try_from(patch::rel32(entry, dispatch.address())) else {
        return false;
    };
    if !TIMER_SLOT.ready() || !TIMER_SLOT.prepare_unwind() {
        return false;
    }
    let original = entry.load_plain::<u64>();
    STATE.entry.original_word.set(original);
    let mut patched = original.to_le_bytes();
    patched[0] = JUMP_REL32;
    patched[1..5].copy_from_slice(&rel.to_le_bytes());
    patched[5] = NOP;
    let patched = u64::from_le_bytes(patched);
    STATE.entry.patched_word.set(patched);
    if !swap(original, patched) {
        return false;
    }
    STATE.entry.seeded.set_raw(seed);
    STATE.entry.initial.set_raw(initial);
    STATE.entry.installed.set(true);
    true
}

/// At the stop: X4's word back; `installed` clears only when the swap found ours.
pub fn restore() {
    if !STATE.entry.installed.is_set() {
        return;
    }
    let restored = swap(STATE.entry.patched_word.get(), STATE.entry.original_word.get());
    STATE.entry.restored.set(restored);
    if restored {
        STATE.entry.installed.set(false);
    }
}
