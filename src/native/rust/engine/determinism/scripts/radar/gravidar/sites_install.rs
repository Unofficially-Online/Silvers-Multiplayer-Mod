//! The install: MoveWorker's publish call aimed at thunk slot 704 (gravidar_defer) and slot 7 of the active
//! unit's vtable swapped for our hook (C's gravidar_swap, gravidar_unit_swap, gravidar_install).
use x4::data::{active_gravidar_unit, gravidar, move_worker};
use x4::patch::{self, PAGE_EXECUTE_READWRITE, PAGE_READWRITE};
use x4::{Address, gate, image, require, thunk};

use super::c_api;
use super::sites_restore::restore;
use super::state::STATE;

/// The thunk slot X4's publish call goes to (gravidar_defer's recipe in x4/thunk_emit.h).
const DEFER_SLOT: thunk::Slot = thunk::Slot::at(704);
/// The byte of the publish call's rel32 within the code word (the word starts one byte before the call).
const REL32_SHIFT_BITS: u32 = 16;

/// The 8-byte code word holding the publish call's rel32.
pub fn publish_word() -> Address {
    image::address(move_worker::proposed::site::RUN_PUBLISH_CALL_WORD.rva)
}

/// The vtable entry of the active unit's slot 7.
pub fn unit_entry() -> Address {
    image::address(active_gravidar_unit::proposed::site::APPLY_SCAN_ENTRY_VTABLE_ENTRY.rva)
}

/// X4's slot 7: the apply of a scan entry.
pub fn x4_apply_entry() -> Address {
    active_gravidar_unit::proposed::function::APPLY_SCAN_ENTRY.entry()
}

/// The code word made writable, `value` in place of `expected` when it still holds it, the protection back and
/// the instruction cache flushed: true when it held `expected` (C's gravidar_swap).
pub fn swap(expected: u64, value: u64) -> bool {
    let word = publish_word();
    let Some(old) = patch::protect_code(word, 8, PAGE_EXECUTE_READWRITE) else {
        return false;
    };
    let actual = word.compare_exchange_u64(expected, value);
    let _ = patch::protect_code(word, 8, old);
    patch::flush_code(word, 8);
    actual == expected
}

/// The vtable entry made writable, `value` in place of `expected` when it still holds it, the protection back:
/// true when it held `expected` (C's gravidar_unit_swap).
pub fn unit_swap(expected: Address, value: Address) -> bool {
    let entry = unit_entry();
    let Some(old) = patch::protect_code(entry, 8, PAGE_READWRITE) else {
        return false;
    };
    let actual = entry.compare_exchange_u64(expected.value() as u64, value.value() as u64);
    let _ = patch::protect_code(entry, 8, old);
    actual == expected.value() as u64
}

/// Every pinned range still X4's: the publish call, the publish, the radar thread's loop, slot 7; with `initial`
/// also the unit lookup.
fn pins_ok(initial: bool) -> bool {
    (!initial || require::pin_ok(&gravidar::function::FIND_UNIT))
        && require::pin_ok(&move_worker::proposed::pin::RUN_GRAVIDAR_PUBLISH_CALL_PIN)
        && require::pin_ok(&gravidar::proposed::pin::PUBLISH_RESULTS_WHOLE)
        && require::pin_ok(&gravidar::proposed::pin::RUN_WHOLE)
        && require::pin_ok(&active_gravidar_unit::proposed::pin::APPLY_SCAN_ENTRY_WHOLE)
}

/// Install on a booted serial-radar session when every range is X4's and the thunk is reachable and ready;
/// `seed` keys the fixture applies, `initial` sets their units' times (C's gravidar_install).
pub fn install(seed: i32, initial: i32) -> bool {
    if gate::boot_mode() == 0
        || c_api::path_options() & 1 == 0
        || !c_api::radar_installed()
        || (initial != 0 && seed == 0)
        || !pins_ok(initial != 0)
    {
        return false;
    }
    // A missing thunk page cannot be reached either (C's distance from a NULL page is out of range).
    let Some(slot) = DEFER_SLOT.code() else {
        return false;
    };
    let call_end = image::address(move_worker::proposed::rva::RUN_PUBLISH_CALL_RETURN);
    let distance = (slot.address().value() as i64).wrapping_sub(call_end.value() as i64);
    let Ok(relative) = i32::try_from(distance) else {
        return false;
    };
    if !DEFER_SLOT.ready() {
        return false;
    }
    let original = publish_word().load_plain::<u64>();
    STATE.original_word.set(original);
    let rel32_mask = 0xffff_ffffu64 << REL32_SHIFT_BITS;
    let patched = (original & !rel32_mask) | (u64::from(relative as u32) << REL32_SHIFT_BITS);
    STATE.patched_word.set(patched);
    if !swap(original, patched) {
        return false;
    }
    STATE.installed.set(1);
    if !unit_swap(x4_apply_entry(), c_api::hook_code()) {
        restore();
        return false;
    }
    STATE.seeded.set(seed);
    STATE.initial.set(initial);
    STATE.unit_installed.set(1);
    true
}
