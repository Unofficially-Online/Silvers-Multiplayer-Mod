//! The pass (pilot_native, stock mode, before the slots' part): the walking update's call site, seat changes,
//! undocked takes, the walkers' checks, a late update; and the call site back at an abnormal stop.
use x4::CText;
use x4::data::{component, universe};

use super::c_api;
use super::questions_resolve::any_walking;
use super::reseat_apply::reseat;
use super::seats_find::fpc_of;
use super::sit_apply::undocked;
use super::state::{STATE, bump, slot};
use super::types::{FIRST_SLOT, LAST_SLOT};
use super::update_apply::update_walkers;
use super::{armed, base, fail_with, read_pointer};

/// X4's walking update call re-pointed through pilot_present's near-page stub (pfslot_hook_install).
fn install() -> bool {
    if STATE.hook_installed.is_set() {
        return true;
    }
    if c_api::site_install() == 0 {
        return false;
    }
    STATE.hook_installed.set(true);
    true
}

/// The call site back as X4 had it (pfslot_hook_uninstall).
fn uninstall() -> bool {
    if !STATE.hook_installed.is_set() {
        return true;
    }
    if c_api::site_uninstall() == 0 {
        return false;
    }
    STATE.hook_installed.set(false);
    true
}

/// A walking slot stays 'seated' for the slot module without a controller: its FPC still its movement controller,
/// its parent still its room, its player alive (pfslot_check).
pub fn check(k: u32) -> bool {
    if c_api::slot_seated(k) == 0 || c_api::slot_walking(k) == 0 {
        return fail_with(c"slot_unseated");
    }
    let player_object = c_api::slot_player(k);
    if fpc_of(player_object) != slot(k).fpc.get() {
        return fail_with(c"slot_fpc_lost");
    }
    match read_pointer(player_object.offset(component::PARENT.offset)) {
        Some(parent) if parent == c_api::slot_at(k) => {}
        _ => return fail_with(c"slot_moved"),
    }
    match player_object.offset(component::REFERENCE_COUNT).read::<i32>() {
        Some(references) if references >= 1 => {}
        _ => return fail_with(c"slot_player_lost"),
    }
    true
}

/// The tick's pass: from the take window to the stop the call site, seat changes, undocked takes and the walkers;
/// at stop+1 the call site back and every walk over (pfslot_pass). False on a failure.
pub fn pass(tick: u64) -> bool {
    let take = c_api::pilot_start().wrapping_sub(c_api::suppress_lead());
    if !armed() {
        return true;
    }
    if STATE.failed.is_set() {
        return false;
    }
    let stop = c_api::pilot_stop();
    if tick == stop.wrapping_add(1) {
        // before the seats' release: no walking update after this
        if !uninstall() {
            return fail_with(c"slot_hook_restore");
        }
        for k in FIRST_SLOT..=LAST_SLOT {
            slot(k).walking.set(0); // the release takes their seats' pointers
        }
        STATE.stage.set(CText::of(c"released"));
        return true;
    }
    if tick > stop {
        return true;
    }
    if !STATE.hook_installed.is_set() {
        if !install() {
            return fail_with(c"slot_hook_install");
        }
        STATE.update_tick.set(if tick != 0 { tick - 1 } else { 0 });
        STATE.stage.set(CText::of(if tick < take { c"early" } else { c"live" }));
    } else {
        let site = universe::proposed::site::FRAME_UPDATE_FPC_CALL_9FE604.rva;
        if !x4::image::bytes_are_in(base(), site, &STATE.site_patched.get()) {
            return fail_with(c"slot_hook_lost");
        }
    }
    if tick < take {
        return true;
    }
    if STATE.stage.get().bytes() == Some(b"early") {
        STATE.stage.set(CText::of(c"live"));
    }
    for k in FIRST_SLOT..=LAST_SLOT {
        if !slot(k).reseat.get().is_null() && !reseat(k) {
            return false; // a sit-down in another ship
        }
    }
    if !undocked() {
        return false; // a docked slot whose ship is free again: its controls
    }
    if !any_walking() {
        return true;
    }
    for k in FIRST_SLOT..=LAST_SLOT {
        if slot(k).walking.get() != 0 && !check(k) {
            return false;
        }
    }
    if STATE.update_tick.get().wrapping_add(1) != tick {
        // X4 skipped the call (no FPC on its own player): update here
        bump(&STATE.late);
        update_walkers();
        if STATE.failed.is_set() {
            return false;
        }
    }
    STATE.stage.set(CText::of(c"walking"));
    true
}

/// An abnormal stop: the call site back (any thread once the frame is out of it; pfslot_restore).
pub fn restore() {
    if !armed() {
        return;
    }
    if !uninstall() {
        STATE.stage.set(CText::of(c"hook_left"));
    }
}
