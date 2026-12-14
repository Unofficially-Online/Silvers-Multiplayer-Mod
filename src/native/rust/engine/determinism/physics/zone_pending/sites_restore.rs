//! Restoration is part of pilot_native's teardown.
use super::c_api;
use super::state::STATE;
use super::x4_needs::LOCK_CALLS;

/// Restore only installed sites that still hold our five bytes.
pub fn restore() {
    for (site, call) in LOCK_CALLS.into_iter().zip(&STATE.calls) {
        if call.installed.is_set() && c_api::swap_call(site, &call.patched.get(), &call.original.get()) {
            call.installed.set(false);
        }
    }
}
