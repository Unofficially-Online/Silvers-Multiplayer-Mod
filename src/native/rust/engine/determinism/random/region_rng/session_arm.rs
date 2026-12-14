//! Arming before the load (U::Region's Move slot to our hook) and the slot back at the stop.
use x4::{Ordering, gate};

use super::c_api;
use super::fields_walk::memo_flush;
use super::state::STATE;
use super::types::{KEY, OBSERVE};

/// Arm once at boot, before the load; a rearm with the same mode answers whether it holds (C's
/// region_rng_arm). Keys need the world identity map.
pub fn arm(mode: i32) -> bool {
    let mode = if mode == KEY { KEY } else { OBSERVE };
    if STATE.armed.get() != 0 {
        return gate::active() && STATE.installed.get() != 0 && STATE.mode.get() == mode;
    }
    if !gate::active()
        || gate::boot_mode() == 0
        || gate::boot_phase() != 0
        || gate::tick() != 0
        || !gate::on_frame_thread()
        || !c_api::world_identity_installed()
        || !c_api::pinned()
        || !c_api::slot_swap(c_api::x4_move(), c_api::move_hook())
    {
        return false;
    }
    memo_flush();
    STATE.installed.set(1);
    STATE.mode.set(mode);
    STATE.armed.set(1);
    STATE.active.swap(1, Ordering::SeqCst);
    true
}

/// At the stop: scopes still open restore their own words; this gives the slot back (C's region_rng_restore).
pub fn restore() {
    if STATE.armed.get() == 0 {
        return;
    }
    STATE.active.swap(0, Ordering::SeqCst);
    if STATE.installed.get() != 0 && c_api::slot_swap(c_api::move_hook(), c_api::x4_move()) {
        STATE.installed.set(0);
    }
    STATE.restored.set(i32::from(STATE.installed.get() == 0));
}
