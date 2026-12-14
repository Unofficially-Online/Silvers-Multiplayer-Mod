//! The player controller's own state row into nav_cadence's ring, skipped when its ship is watched (the watch row
//! has it) and when nothing changed (C: nav_player_row).
use x4::Address;
use x4::data::{component, navigation_controller};

use super::c_api;
use super::state::STATE;
use super::types::{CadenceSample, ROW_ACTOR_NONE, ShipState};

/// The portable key of the controller's ship; None (counted) when its ship or key is missing.
fn ship_key(controller: Address) -> Option<u64> {
    let ship =
        controller.offset(navigation_controller::OWNER).read::<Address>().filter(|ship| !ship.is_null());
    let runtime =
        ship.and_then(|ship| ship.offset(component::RUNTIME_ID.offset).read::<u64>()).filter(|&r| r != 0);
    let key = runtime.map_or(0, c_api::world_identity_key);
    if key == 0 {
        STATE.counts.unmapped.set(STATE.counts.unmapped.get().wrapping_add(1));
        return None;
    }
    let saved = c_api::world_identity_lookup(runtime.unwrap_or(0));
    if saved != 0 && (0..c_api::nav_cadence_watch_count()).any(|i| c_api::nav_cadence_watch_id(i) == saved) {
        return None; // the watch row has it
    }
    Some(key)
}

/// Push the controller's state row when it changed since the last one.
pub fn row(controller: Address) {
    let mut sample = CadenceSample::default();
    if !c_api::nav_cadence_read(controller, &mut sample) {
        return;
    }
    let Some(key) = ship_key(controller) else {
        return;
    };
    let mut now = ShipState::ZERO;
    c_api::nav_cadence_fixture_state(controller, &sample, &mut now);
    if STATE.seen.is_set() && c_api::nav_cadence_state_same(&now, &STATE.last.get()) {
        return;
    }
    STATE.seen.set(true);
    STATE.last.set(now);
    STATE.counts.rows.set(STATE.counts.rows.get().wrapping_add(1));
    c_api::nav_cadence_push(ROW_ACTOR_NONE, key, &now);
}
