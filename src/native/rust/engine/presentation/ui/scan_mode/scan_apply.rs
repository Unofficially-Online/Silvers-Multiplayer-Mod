//! The deep scan stepped at a slot's replay of the tick (slot 1 canonical, slot k inside its scope), as X4's own
//! per-frame update does it (that update is jumped over); and this client's player starting the scan of its target.
use x4::Address;
use x4::data::{component, player};

use super::c_api;
use super::state::STATE;
use super::types::{GRACE_NONE, GRACE_NONE_BELOW, GRACE_SECONDS, RATE};

/// One player's scan step at `now` (game seconds); answers 1 as C (C: scm_scan_step).
pub fn scan_step(player_object: Address, now: f64) -> i32 {
    if !c_api::scan_on() || player_object.is_null() {
        return 1;
    }
    let target = match player_object.offset(player::SCAN_TARGET).read::<usize>() {
        Some(target) if target != 0 => Address::new(target),
        _ => return 1,
    };
    let Some(mut progress) = player_object.offset(player::SCAN_PROGRESS).read::<f32>() else {
        return 1;
    };
    let Some(grace) = player_object.offset(player::SCAN_GRACE_UNTIL).read::<f64>() else {
        return 1;
    };
    let Some(level) = player_object.offset(player::SCAN_LEVEL).read::<i32>() else {
        return 1;
    };
    STATE.scan_ticks.set(STATE.scan_ticks.get() + 1);
    let alive = target.offset(component::IN_UNIVERSE.offset).read::<u8>();
    if alive.is_none_or(|alive| alive == 0) {
        c_api::abort(player_object);
        STATE.scan_lost.set(STATE.scan_lost.get() + 1);
        return 1;
    }
    // X4's test is "can this scan start": it says no for a target the player already scans, so the field is
    // emptied for the question.
    player_object.offset(player::SCAN_TARGET).store_plain::<usize>(0);
    let on = c_api::can(player_object, target);
    player_object.offset(player::SCAN_TARGET).store_plain::<usize>(target.value());
    if on {
        progress += (c_api::step_dt() * RATE) as f32; // the step's game time (SETA: session/seta)
        player_object.offset(player::SCAN_PROGRESS).store_plain::<f32>(progress);
        player_object.offset(player::SCAN_GRACE_UNTIL).store_plain::<f64>(GRACE_NONE);
        if progress >= 1.0 {
            c_api::finish(player_object, target, level);
            STATE.scan_finished.set(STATE.scan_finished.get() + 1);
            c_api::hud_finish_c(player_object);
        }
        return 1;
    }
    if grace <= GRACE_NONE_BELOW {
        player_object.offset(player::SCAN_GRACE_UNTIL).store_plain::<f64>(now + GRACE_SECONDS);
        return 1;
    }
    if now > grace {
        c_api::abort(player_object);
        STATE.scan_aborted.set(STATE.scan_aborted.get() + 1);
    }
    1
}

/// This client's player starts the scan of its soft target through the wrapper the UI's scan action ends in; the
/// wrapper is handed the universe's player, as X4's UI hands it (C: scm_scan_script).
pub fn scan_script() -> bool {
    let own = c_api::slot_player(c_api::own_slot());
    if !c_api::scan_on() || own.is_null() || c_api::native_player().is_null() {
        return false;
    }
    let target = match own.offset(player::proposed::SOFT_TARGET).read::<u64>() {
        Some(target) if target != 0 => target,
        _ => return false,
    };
    let found = c_api::component_of(target);
    if found.is_null() {
        return false;
    }
    c_api::call_scan_start(found)
}
