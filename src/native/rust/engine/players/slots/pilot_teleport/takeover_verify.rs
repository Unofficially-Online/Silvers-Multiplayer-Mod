//! The fail-safe: X4 took a slot player (stop 222): its camera or its place in X4's tree, checked every tick and
//! when pilot_slots' parent check fails.
use x4::{Address, CText, data};

use super::c_api::{self, PLAYER_SLOTS, SUPPRESS_LEAD_TICKS};
use super::entry_install::install;
use super::fail;
use super::state::STATE;

/// X4 took slot `slot`'s player: it gave it a camera, or (its body not ours in the tree) holds it in its parent's
/// child table; None not taken (ptele_x4_took).
fn x4_took(slot: u32) -> Option<CText> {
    let player = c_api::slot_player(slot);
    if c_api::slot_seated(slot) == 0 || player.is_null() {
        return None;
    }
    if let Some(camera) = player.offset(data::player::CAMERA).read::<Address>()
        && !camera.is_null()
        && camera != c_api::body_no_camera()
    {
        return Some(CText::of(c"slot_camera"));
    }
    if (c_api::body_mask() >> (slot - 1)) & 1 == 0 && c_api::slot_listed(player) != 0 {
        return Some(CText::of(c"slot_connected"));
    }
    None
}

/// pilot_slots' parent check failed for slot `slot` at a scope's exit: did X4 take its player (ptele_moved).
pub fn moved(slot: u32) {
    if STATE.armed.get() == 0 || c_api::failed() != 0 || slot < 2 || slot > PLAYER_SLOTS as u32 {
        return;
    }
    if let Some(why) = x4_took(slot) {
        STATE.failed_slot.set(slot);
        fail(why);
    }
}

/// pilot_native's pass, every tick before the foot slots' pass: the entry back to X4's the tick after the stop,
/// the entry still ours and no slot player taken while the session runs; false stops (222) (ptele_pass).
pub fn pass(tick: u64) -> bool {
    let take = c_api::pilot_start().wrapping_sub(SUPPRESS_LEAD_TICKS);
    if STATE.armed.get() == 0 {
        return true;
    }
    if c_api::failed() != 0 {
        return false;
    }
    let stop = c_api::pilot_stop();
    if tick == stop.wrapping_add(1) {
        // Before the seats' release: X4's handler for everybody from here.
        if !install(false) {
            return fail(CText::of(c"teleport_entry_restore"));
        }
        STATE.stage.set(CText::of(c"released"));
        return true;
    }
    if tick < take || tick > stop {
        return true;
    }
    if STATE.installed.get() != 0 && c_api::entry_ours() == 0 {
        return fail(CText::of(c"teleport_entry_lost"));
    }
    for slot in 2..=PLAYER_SLOTS as u32 {
        if let Some(why) = x4_took(slot) {
            STATE.failed_slot.set(slot);
            return fail(why);
        }
    }
    STATE.stage.set(CText::of(c"live"));
    true
}
