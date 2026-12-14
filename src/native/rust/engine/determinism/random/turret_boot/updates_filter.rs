//! The site's target: X4's weapon-mode update, skipped before the first admitted step (C's tboot_before_steps and
//! tboot_update).
use x4::c::Opaque;
use x4::data::turret_manager;
use x4::{Ordering, gate};

use super::state::STATE;
use super::types::{PHASE_ADMITTED, UpdateFn};

/// Before the first admitted step: the boot frames and the load.
pub fn before_steps() -> bool {
    gate::active() && (gate::boot_phase() != PHASE_ADMITTED || gate::tick() == 0)
}

/// The trampoline's target with X4's arguments: skip, or X4's update (counted by thread).
pub fn update(manager: Opaque, turret: Opaque) {
    let original: UpdateFn = STATE
        .original_test
        .get()
        .unwrap_or_else(|| turret_manager::proposed::function::UPDATE_WEAPON_MODE.as_c_fn());
    STATE.calls.fetch_add(1, Ordering::SeqCst);
    let installed = STATE.installed.get() != 0;
    if installed && before_steps() {
        STATE.skipped.fetch_add(1, Ordering::SeqCst);
        return;
    }
    if installed && gate::active() && !gate::on_frame_thread() {
        STATE.foreign.fetch_add(1, Ordering::SeqCst);
    } else {
        STATE.run.fetch_add(1, Ordering::SeqCst);
    }
    original(manager, turret);
}
