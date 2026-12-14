//! Putting X4's own update back into the vtable entry at the stop (C's nav_restore).
use x4::data::navigation_controller;

use super::c_api;
use super::entry_install::entry_swap;
use super::state::STATE;

/// X4's update back in place of our wrapper, when installed; installed is cleared only when that worked.
pub fn restore() {
    if STATE.installed.get() == 0 {
        return;
    }
    let restored = entry_swap(c_api::hook_code(), navigation_controller::proposed::function::UPDATE.entry());
    STATE.restored.set(i32::from(restored));
    if restored {
        STATE.installed.set(0);
    }
}
