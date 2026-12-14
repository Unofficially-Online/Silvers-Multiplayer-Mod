//! The two patches: the Steering vtable's update entry swapped to our update, and with the keyed initial
//! angles the constructor's first bytes swapped for a jump to thunk slot 640's dispatch; both at boot after
//! the pins, back at the stop (C's flight_swap, flight_ctor_swap, flight_ctor_install, flight_install,
//! flight_restore).
use core::ffi::CStr;

use x4::data::{random, steering_flight_control_model as steering};
use x4::{Address, gate, image, os, patch, pin_ok};

use super::c_api;
use super::state::STATE;
use super::types::{CTOR_SLOT, JUMP_LENGTH, JUMP_REL32};

/// The old fixed-tick mod owns X4's timing: with it loaded the hook stays out.
const FIXED_TICK_DLL: &CStr = c"x4lan_fixedtick_64.dll";

/// The Steering model's update entry in its vtable (C's X4P(FLIGHT_ENTRY)).
pub fn entry() -> Address {
    image::address(steering::proposed::site::VTABLE_UPDATE.rva)
}

/// X4's update as the entry holds it (C's X4P(FLIGHT_UPDATE)).
pub fn x4_update() -> Address {
    image::address(steering::function::STEP.rva)
}

/// The constructor's entry (C's X4P(FLIGHT_CTOR)).
pub fn ctor_entry() -> Address {
    image::address(steering::proposed::site::CONSTRUCT.rva)
}

/// The entry from `expected` to `value` by one pointer compare-and-swap under a read-write protection change;
/// whether it held `expected` (C's flight_swap).
pub fn swap(expected: Address, value: Address) -> bool {
    patch::swap_entry(entry(), expected, value)
}

/// The constructor's first eight bytes from `expected` to `value` by one compare-and-swap, the instruction
/// cache flushed (C's flight_ctor_swap).
pub fn ctor_swap(expected: u64, value: u64) -> bool {
    patch::swap_code::<u64>(ctor_entry(), expected, value)
}

/// The constructor's jump to the slot's dispatch (the whole function already pinned by install): the dispatch
/// within a rel32, the slot ready, then the swap.
fn ctor_install() -> bool {
    // No thunk page: C's distance from a null page fails its range check; no dispatch is the same refusal.
    let Some(dispatch) = CTOR_SLOT.dispatch() else {
        return false;
    };
    let Ok(rel) = i32::try_from(patch::rel32(ctor_entry(), dispatch.address())) else {
        return false;
    };
    if !CTOR_SLOT.ready() {
        return false;
    }
    let original = ctor_entry().load_plain::<u64>();
    STATE.ctor_original_word.set(original);
    let mut patched = original.to_le_bytes();
    patched[0] = JUMP_REL32;
    patched[1..JUMP_LENGTH].copy_from_slice(&rel.to_le_bytes());
    let patched = u64::from_le_bytes(patched);
    STATE.ctor_patched_word.set(patched);
    if !ctor_swap(original, patched) {
        return false;
    }
    STATE.ctor_installed.set(true);
    true
}

/// Install at boot: no fixed-tick DLL, refresh only with full, the pins (with the initial angles also the
/// seed, the constructor and X4's draw), the swap, the switches, the constructor's jump. False: stop 28.
pub fn install(seed: i32, full: i32, refresh: i32, initial: i32) -> bool {
    if gate::boot_mode() == 0
        || os::module_loaded_c(FIXED_TICK_DLL)
        || (refresh != 0 && full == 0)
        || !pin_ok(&steering::proposed::pin::STEP_HEAD)
    {
        return false;
    }
    if initial != 0
        && (seed == 0
            || !pin_ok(&steering::proposed::pin::CONSTRUCT_WHOLE)
            || !pin_ok(&random::function::FLOAT_RANGE))
    {
        return false;
    }
    if !swap(x4_update(), c_api::hook_address()) {
        return false;
    }
    STATE.seeded.set_raw(seed);
    STATE.full.set_raw(full);
    STATE.avoidance_refresh.set_raw(refresh);
    STATE.initial.set_raw(initial);
    STATE.installed.set(true);
    initial == 0 || ctor_install()
}

/// At the stop: the constructor's bytes back, then X4's update in the entry; each patch counts as gone only
/// when its swap found ours (C's flight_restore).
pub fn restore() {
    if STATE.ctor_installed.is_set() {
        let restored = ctor_swap(STATE.ctor_patched_word.get(), STATE.ctor_original_word.get());
        STATE.ctor_restored.set(restored);
        if restored {
            STATE.ctor_installed.set(false);
        }
    }
    if !STATE.installed.is_set() {
        return;
    }
    let restored = swap(c_api::hook_address(), x4_update());
    STATE.restored.set(restored);
    if restored {
        STATE.installed.set(false);
    }
}
