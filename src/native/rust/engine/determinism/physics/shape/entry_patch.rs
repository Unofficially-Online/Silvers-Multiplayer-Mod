//! The detour: Body_UpdateShape's first eight bytes swapped for a jump to the thunk slot's dispatch at boot,
//! and back at the stop (C's shape_swap, shape_install, shape_restore).
use x4::data::{body, id_base, physics, x_phys_body};
use x4::require::pin_ok;
use x4::{Address, gate, image, os, patch};

use super::state::STATE;
use super::types::*;

/// The old fixed-tick mod patches the same code: with it loaded the hook refuses.
const FIXED_TICK_DLL: &core::ffi::CStr = c"x4lan_fixedtick_64.dll";

/// Body_UpdateShape's entry (C's X4P(SHAPE_ENTRY)).
pub fn entry() -> Address {
    image::address(body::proposed::pin::UPDATE_SHAPE_HEAD.rva)
}

/// One compare-and-swap of the entry's first eight bytes, so no thread runs half a patch (C's shape_swap:
/// VirtualProtect, the interlocked swap, the protection back, the instruction cache flushed).
pub fn swap(expected: u64, value: u64) -> bool {
    patch::swap_code::<u64>(entry(), expected, value)
}

/// The code the module was written for besides the entry's head: the holder's due update and ID assignment;
/// with the docks also the entry through its refresh call, the refresh and its interval.
fn pins(docking: bool) -> bool {
    if !pin_ok(&x_phys_body::proposed::function::PHYSICS_SHAPE_HOLDER_DUE_UPDATE)
        || !pin_ok(&id_base::proposed::function::ASSIGN_NEW_ID)
    {
        return false;
    }
    !docking
        || (pin_ok(&body::proposed::pin::UPDATE_SHAPE_REFRESH_BLOCK)
            && pin_ok(&physics::proposed::function::SHAPE_REFRESH)
            && pin_ok(&physics::proposed::function::SHAPE_REFRESH_INTERVAL))
}

/// Install at boot (C's shape_install): no fixed-tick DLL, the pins, docks only keyed with the first refresh,
/// full only with docks, the dispatch within a rel32, the slot ready; then the swap; the switches kept.
pub fn install(seed: i32, initial: i32, docking: i32, full: i32) -> bool {
    if full != 0 && docking == 0 {
        return false;
    }
    let head = &body::proposed::pin::UPDATE_SHAPE_HEAD;
    if gate::boot_mode() == 0 || os::module_loaded_c(FIXED_TICK_DLL) || !pin_ok(head) {
        return false;
    }
    if (docking != 0 && (seed == 0 || initial == 0)) || !pins(docking != 0) {
        return false;
    }
    // No thunk page: C's distance from a null page fails its range check; no dispatch is the same refusal.
    let Some(dispatch) = SHAPE_SLOT.dispatch() else {
        return false;
    };
    let Ok(rel) = i32::try_from(patch::rel32(entry(), dispatch.address())) else {
        return false;
    };
    if !SHAPE_SLOT.ready() {
        return false;
    }
    let original = entry().load_plain::<u64>();
    STATE.original_word.set(original);
    let mut patched = original.to_le_bytes();
    patched[0] = JUMP_REL32;
    patched[1..JUMP_LENGTH].copy_from_slice(&rel.to_le_bytes());
    let patched = u64::from_le_bytes(patched);
    STATE.patched_word.set(patched);
    if !swap(original, patched) {
        return false;
    }
    STATE.seeded.set(seed);
    STATE.initial.set(initial);
    STATE.docking.set(docking);
    STATE.dock_full.set(full);
    STATE.installed.set(1);
    true
}

/// At the stop: X4's word back; installed clears only when the swap found ours (C's shape_restore).
pub fn restore() {
    if STATE.installed.get() == 0 {
        return;
    }
    let restored = swap(STATE.patched_word.get(), STATE.original_word.get());
    STATE.restored.set(i32::from(restored));
    if restored {
        STATE.installed.set(0);
    }
}
