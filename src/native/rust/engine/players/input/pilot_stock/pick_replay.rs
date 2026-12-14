//! The triggers and the camera pick a record carries (C: pilot_stock/trigger_pick.h): each slot's pick of the
//! replayed tick (pilot_bomb reads it), and the secondary trigger of this client's capture.
use super::c_api::{FAMILY_MISSILES, PILOT_SLOTS, families, fire_armed, fire_buttons, fire2_scripted};
use super::focus_check::focused;
use super::state::STATE;
use super::types::{FLAG_PICK, PickState, Record};

/// Player slot `slot`'s pick of tick `tick`: the record's pick when it carries one, else none (C:
/// pstk_pick_replay).
pub fn pick_replay(slot: u32, tick: u64, r: Option<&Record>) {
    if !(1..=PILOT_SLOTS as u32).contains(&slot) {
        return;
    }
    let mut p = PickState { tick, ..PickState::default() }; // C's memset, then the tick
    if let Some(r) = r.filter(|r| r.flags & FLAG_PICK != 0) {
        p.pick = r.pick;
        p.point = r.pick_point;
        p.vector = r.pick_vector;
        p.distance = r.pick_distance;
    }
    STATE.picks.set_at(slot as usize - 1, p);
}

/// The secondary trigger the record carries: only with pilot fire and the UI replay's missile family (C:
/// pstk_fire2_held).
pub fn fire2_held() -> bool {
    fire_armed()
        && families() & FAMILY_MISSILES != 0
        && ((fire_buttons() & 4 != 0 && focused()) || fire2_scripted())
}
