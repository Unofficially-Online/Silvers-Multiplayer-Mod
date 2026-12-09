//! The switches: the walk's mask, the restamp, the fast steps and the early-read test, each armed once on the UI
//! thread before the first admitted frame (C: path_det_pins, path_det_arm, path_det_restamp_arm,
//! path_det_fast_arm, path_det_early_arm).
use x4::Ordering;

use super::c_api;
use super::state::STATE;
use super::types::REFRESH_BIT;
use x4::data::{controllable, navigation_controller, pathing_manager, player_controller, timer};

/// The highest mask (both bits).
const MASK_MAX: u32 = REFRESH_BIT | super::types::BUDGET_BIT;
/// The early test's largest period, in ticks.
const EARLY_EVERY_MAX: u32 = 100_000;
/// The early test's most controllers.
const EARLY_COUNT_MAX: u32 = 64;

/// X4's code the walk depends on still matches its pins.
pub fn pins() -> bool {
    x4::pin_ok(&navigation_controller::proposed::pin::REFRESH_FROM_PATHING_STATE_WHOLE)
        && x4::pin_ok(&timer::function::SYNC_THREAD_GAME_TIME)
        // UpdateBatch around (not including) the agent-hook rel32.
        && x4::pin_ok(&pathing_manager::proposed::pin::UPDATE_BATCH_BEFORE_AGENT_CALL)
        && x4::pin_ok(&pathing_manager::proposed::pin::UPDATE_BATCH_AFTER_AGENT_CALL)
        && x4::pin_ok(&pathing_manager::proposed::function::ASSIGN_AGENT_TO_BATCH)
        && x4::pin_ok(&pathing_manager::proposed::pin::CONSTRUCT_BUDGET_STORE)
        // Players' controllers: built on a NavigationController, their transform reader, the rebuild at stand-up.
        && x4::pin_ok(&player_controller::proposed::function::CONSTRUCT_FROM)
        && x4::pin_ok(&navigation_controller::function::CONSTRUCT_FROM)
        && x4::pin_ok(&player_controller::proposed::pin::GET_TRANSFORM_WHOLE)
        && x4::pin_ok(&controllable::proposed::function::REBUILD_NAVIGATION_CONTROLLER)
}

/// Not yet issued, on the UI thread, in a session: when the later switches may be armed.
fn walk_armed_before_first_frame() -> bool {
    STATE.switches.armed.load(Ordering::Relaxed) != 0
        && STATE.switches.mask.get() & REFRESH_BIT != 0
        && c_api::stats_active() != 0
        && c_api::stats_issued() == 0
        && x4::os::thread_id() == c_api::ui_thread()
}

/// Arm the walk with `mask` (bit 1 the walk, bit 2 the budget); a loading-UI reload accepts only the same mask.
pub fn arm(mask: u32) -> bool {
    if STATE.switches.armed.load(Ordering::Relaxed) != 0 {
        return c_api::stats_active() != 0 && STATE.switches.mask.get() == mask;
    }
    if mask == 0
        || mask > MASK_MAX
        || c_api::stats_active() == 0
        || c_api::boot_mode() == 0
        || c_api::boot_phase() != 0
        || c_api::stats_issued() != 0
        || x4::os::thread_id() != c_api::ui_thread()
        || c_api::path_installed() == 0
        || (mask & REFRESH_BIT != 0 && c_api::path_options() & 1 == 0)
        || !pins()
    {
        return false;
    }
    STATE.switches.mask.set(mask);
    STATE.switches.armed.swap(1, Ordering::SeqCst);
    true
}

/// Arm the restamp (native_gate_nav_walk_stamp) after the walk; again: true.
pub fn restamp_arm() -> bool {
    if STATE.switches.restamp.load(Ordering::Relaxed) != 0 {
        return true;
    }
    if !walk_armed_before_first_frame() {
        return false;
    }
    STATE.switches.restamp.swap(1, Ordering::SeqCst);
    true
}

/// Arm the fast steps (1 on, 2 check) after the walk; again: the same mode.
pub fn fast_arm(mode: u32) -> bool {
    if !(1..=2).contains(&mode) {
        return false;
    }
    if STATE.switches.fast.load(Ordering::Relaxed) != 0 {
        return STATE.switches.fast.load(Ordering::Relaxed) as u32 == mode;
    }
    if !walk_armed_before_first_frame() {
        return false;
    }
    STATE.switches.fast.swap(mode as i32, Ordering::SeqCst);
    true
}

/// Arm the early-read test (every N ticks, the first K controllers) after the walk; again: the same values.
pub fn early_arm(every: u32, count: u32) -> bool {
    if every == 0 || every > EARLY_EVERY_MAX || count == 0 || count > EARLY_COUNT_MAX {
        return false;
    }
    if STATE.early.every.get() != 0 {
        return STATE.early.every.get() == every && STATE.early.count.get() == count;
    }
    if !walk_armed_before_first_frame() {
        return false;
    }
    STATE.early.count.set(count);
    STATE.early.every.set(every);
    true
}
