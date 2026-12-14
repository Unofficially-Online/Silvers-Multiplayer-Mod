//! The arm: X4's call of Move re-aimed at the hold's thunk slot by one compare-and-swap of the call's aligned word
//! (UI thread, at boot before the load; idempotent on a loading-UI reload).
use x4::data::{ai_director, universe};
use x4::{CText, Ordering, gate, image, patch, thunk};

use super::pins_verify::pinned;
use super::state::STATE;
use super::types::HOLD_SLOT_OFFSET;

/// The gate's thunk slot X4's call is aimed at (BOOT_HOLD_THUNK; x4/thunk_emit.h's recipe).
const HOLD_SLOT: thunk::Slot = thunk::Slot::at(HOLD_SLOT_OFFSET);
/// The first byte of `call rel32`.
const CALL_OPCODE: u8 = 0xe8;
/// Bytes of the call instruction.
const CALL_BYTES: usize = 5;

/// The call's aligned word swapped from `expected` to `value` under VirtualProtect, the instruction cache
/// flushed; false when the protection was refused or the word was not `expected` (boot_hold_swap).
pub fn swap(expected: u64, value: u64) -> bool {
    patch::swap_code::<u64>(word(), expected, value)
}

/// Install the hold once: true when it is armed and installed in a running session (boot_hold_arm).
pub fn arm() -> bool {
    if STATE.armed.get() != 0 {
        return gate::active() && STATE.installed.get() != 0;
    }
    let slot = HOLD_SLOT.code(); // C's thunk page pointer (NULL before the page exists)
    if !gate::active()
        || gate::boot_mode() == 0
        || gate::boot_phase() != 0
        || gate::tick() != 0
        || !gate::on_frame_thread()
        || slot.is_none()
        || !pinned()
        || !HOLD_SLOT.ready()
    {
        return false;
    }
    let site = image::address(universe::proposed::site::FRAME_UPDATE_AI_MOVE_CALL_SITE.rva);
    let mut call = [0u8; CALL_BYTES];
    if !site.read_into(&mut call) || call[0] != CALL_OPCODE {
        return false;
    }
    let rel = i32::from_le_bytes([call[1], call[2], call[3], call[4]]);
    let move_entry = image::address(ai_director::function::MOVE.rva);
    if site.value().wrapping_add(CALL_BYTES).wrapping_add_signed(rel as isize) != move_entry.value() {
        return false;
    }
    let Some(slot) = slot else {
        return false; // unreachable: refused above
    };
    let Ok(aimed) = i32::try_from(patch::rel32(site, slot.address())) else {
        return false;
    };
    let original = word().load_plain::<u64>();
    STATE.original_word.set(original);
    STATE.patched_word.set(patched(original, aimed));
    if !swap(STATE.original_word.get(), STATE.patched_word.get()) {
        return false;
    }
    STATE.installed.set(1);
    STATE.armed.set(1);
    STATE.stage.set(CText::of(c"armed"));
    STATE.active.swap(1, Ordering::SeqCst);
    true
}

/// The call's aligned word (BOOT_HOLD_WORD).
fn word() -> x4::Address {
    image::address(universe::proposed::site::FRAME_UPDATE_AI_MOVE_CALL_WORD.rva)
}

/// `original` with the call's rel32 (bytes BOOT_HOLD_SITE + 1 - BOOT_HOLD_WORD .. + 4) set to `rel`.
fn patched(original: u64, rel: i32) -> u64 {
    let at = (universe::proposed::site::FRAME_UPDATE_AI_MOVE_CALL_SITE.rva + 1
        - universe::proposed::site::FRAME_UPDATE_AI_MOVE_CALL_WORD.rva) as usize;
    let mut bytes = original.to_le_bytes();
    bytes[at..at + 4].copy_from_slice(&rel.to_le_bytes());
    u64::from_le_bytes(bytes)
}
