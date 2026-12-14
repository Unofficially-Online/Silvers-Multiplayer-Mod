//! The vtable entry in and out: AIScriptContext's OnGravidarHasScanned entry swapped between X4's handler and
//! our hook by one compare-and-swap (C's radar_swap, radar_install, radar_restore).
use x4::data::{ai_script_context, script_event_handler};
use x4::{Address, image, patch, pin_ok};

use super::c_api;
use super::state::STATE;

/// X4's handler (C's X4P(RADAR_HANDLER)).
pub fn x4_handler() -> Address {
    image::address(script_event_handler::function::ON_GRAVIDAR_HAS_SCANNED.rva)
}

/// The vtable entry naming the handler (C's X4P(RADAR_ENTRY)).
pub fn entry() -> Address {
    image::address(ai_script_context::proposed::site::VTABLE_ON_GRAVIDAR_HAS_SCANNED_ENTRY.rva)
}

/// The entry from `expected` to `value`, the page writable for the swap only (C's radar_swap).
pub fn swap(expected: Address, value: Address) -> bool {
    patch::swap_entry(entry(), expected, value)
}

/// At the start, after the AI hooks: a boot with the AI hooks, X4's handler pinned, the entry swapped to our
/// hook (C's radar_install).
pub fn install() -> bool {
    if c_api::boot_mode() == 0
        || c_api::ai_installed() == 0
        || !pin_ok(&script_event_handler::proposed::pin::ON_GRAVIDAR_HAS_SCANNED_WHOLE)
        || !swap(x4_handler(), c_api::hook_address())
    {
        return false;
    }
    STATE.installed.set(true);
    true
}

/// At the stop: X4's handler back in the entry when ours is there (C's radar_restore).
pub fn restore() {
    if !STATE.installed.is_set() {
        return;
    }
    let restored = swap(c_api::hook_address(), x4_handler());
    STATE.restored.set(restored);
    if restored {
        STATE.installed.set(false);
    }
}
