//! Arming, once on the UI thread of a booted session before its first step, with the world identities installed:
//! pins, both slot-998 entries still X4's, counters reset, both entries swapped to our hook (the first put back
//! when the second fails) (C's wfire_arm, wfire_swap).
use core::ffi::CStr;
use core::sync::atomic::Ordering;

use x4::data::{turret, weapon};
use x4::{Address, CText, gate, image, patch};

use super::state::STATE;
use super::types::*;
use super::{c_api, pins_verify};

/// The slot-998 entries: U::Weapon's, U::Turret's (C's wfire_entries).
const ENTRY_RVAS: [u32; ENTRIES] =
    [weapon::proposed::site::VTABLE_MAKE_SHOT_SLOT.rva, turret::proposed::site::VTABLE_MAKE_SHOT_SLOT.rva];

/// Entry `i` in the running image.
pub fn entry(i: usize) -> Address {
    image::address(ENTRY_RVAS[i])
}

/// X4's shot function as the entries hold it.
pub fn x4_entry_value() -> Address {
    image::address(weapon::proposed::function::MAKE_SHOT.rva)
}

/// One pointer compare-and-swap of entry `i` under a read-write protection change; whether it held `expected`
/// (C's wfire_swap).
pub fn entry_swap(i: usize, expected: Address, value: Address) -> bool {
    patch::swap_entry(entry(i), expected, value)
}

/// Record why arming stopped; always false.
fn refuse(why: &'static CStr) -> bool {
    STATE.stage.set(CText::of(why));
    false
}

/// Every counter and the ordinal table as before a first arming.
fn counters_reset() {
    for ordinal in &STATE.ordinals {
        ordinal.key.set(0);
        ordinal.tick.set(0);
        ordinal.count.set(0);
    }
    STATE.keyed.set(0);
    STATE.native.set(0);
    STATE.unmapped.set(0);
    STATE.frame_keyed.set(0);
    STATE.table_full.set(0);
    STATE.tick.set(u64::MAX);
    STATE.failures.store(0, Ordering::SeqCst);
    STATE.restored.set(false);
}

/// Arm (C's wfire_arm): true when armed now, or already armed while a session runs.
pub fn module_arm() -> bool {
    if STATE.installed.is_set() {
        return gate::active();
    }
    if !gate::active()
        || gate::boot_mode() == 0
        || gate::boot_phase() != 0
        || gate::tick() != 0
        || !gate::on_frame_thread()
    {
        return false;
    }
    if c_api::world_identity_installed() == 0 {
        return refuse(c"needs");
    }
    if !pins_verify::pins_verify() {
        return refuse(c"pins");
    }
    for i in 0..ENTRIES {
        if entry(i).load_plain::<Address>() != x4_entry_value() {
            return refuse(c"entry");
        }
    }
    counters_reset();
    let hook = c_api::hook_code();
    for i in 0..ENTRIES {
        if !entry_swap(i, x4_entry_value(), hook) {
            for j in 0..i {
                entry_swap(j, hook, x4_entry_value());
            }
            STATE.swapped.set(0);
            return refuse(c"cas");
        }
        STATE.swapped.set(STATE.swapped.get() | (1 << i));
    }
    STATE.installed.set(true);
    STATE.stage.set(CText::of(c"armed"));
    true
}
