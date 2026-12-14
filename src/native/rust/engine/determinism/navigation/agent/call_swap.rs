//! UpdateBatch's call of X4's Agent update: its rel32 aimed at thunk slot 256 (whose jump leads to the update
//! wrapper) and back, by one compare-and-swap (agent_install, agent_swap, agent_restore).
use core::ffi::CStr;

use x4::data::navigation_agent::proposed::pin::UPDATE_HEAD;
use x4::data::pathing_manager::proposed::{
    pin::UPDATE_BATCH_CALL_AGENT_WINDOW, site::UPDATE_BATCH_CALL_AGENT,
};
use x4::{Address, gate, image, os, patch, pin_ok};

use super::state::STATE;
use super::types::{REL_BYTES, UPDATE_SLOT};

/// A foreign fixed-tick DLL that owns X4's timing: with it loaded the hook stays out.
const FOREIGN_MODULE: &CStr = c"x4lan_fixedtick_64.dll";

/// The call's rel32 in the running image (C's X4P(AGENT_REL)).
fn rel_at() -> Address {
    image::address(UPDATE_BATCH_CALL_AGENT.rva)
}

/// Swap the call's rel32 from `expected` to `value` (protection raised, one CAS, protection back, flush);
/// true when the call held `expected`.
pub fn swap(expected: i32, value: i32) -> bool {
    let at = rel_at();
    let Some(old) = patch::protect_code(at, REL_BYTES, patch::PAGE_EXECUTE_READWRITE) else {
        return false;
    };
    let actual = at.compare_exchange_i32(expected, value);
    // C ignores the answer of the protection's way back.
    let _ = patch::protect_code(at, REL_BYTES, old);
    patch::flush_code(at, REL_BYTES);
    actual == expected
}

/// Install at boot: a snapshot boot, no fixed-tick DLL, both pins, the slot within a rel32 of the call and
/// ready, then the swap. `seed` and `full` are the boot options (C's ints, kept as given).
pub fn install(seed: i32, full: i32) -> bool {
    if gate::boot_mode() == 0
        || os::module_loaded_c(FOREIGN_MODULE)
        || !pin_ok(&UPDATE_BATCH_CALL_AGENT_WINDOW)
        || !pin_ok(&UPDATE_HEAD)
    {
        return false;
    }
    // No thunk page: C's distance from a null page fails its range check; no slot code is the same refusal.
    let Some(stub) = UPDATE_SLOT.code() else {
        return false;
    };
    let at = rel_at();
    // The call's next instruction follows its rel32 (C's `stub - (X4P(AGENT_REL) + 4)`).
    let distance = (stub.address().value() as i64).wrapping_sub(at.value().wrapping_add(REL_BYTES) as i64);
    let Ok(patched) = i32::try_from(distance) else {
        return false;
    };
    if !UPDATE_SLOT.ready() {
        return false;
    }
    let original = at.load_plain::<i32>();
    STATE.patch.original_rel.set(original);
    STATE.patch.patched_rel.set(patched);
    if !swap(original, patched) {
        return false;
    }
    STATE.patch.seeded.set_raw(seed);
    STATE.patch.full.set_raw(full);
    STATE.patch.installed.set(true);
    true
}

/// At the stop: X4's rel32 back; `installed` clears only when the swap found ours.
pub fn restore() {
    if !STATE.patch.installed.is_set() {
        return;
    }
    let restored = swap(STATE.patch.patched_rel.get(), STATE.patch.original_rel.get());
    STATE.patch.restored.set(restored);
    if restored {
        STATE.patch.installed.set(false);
    }
}
