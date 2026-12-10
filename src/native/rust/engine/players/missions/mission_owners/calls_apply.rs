//! Replayed calls of a slot (ui_missions, ui_replay, ui_build, conversation_owner): inside slot k's scope and
//! faction for the call; every per-call state is reset at its end.
use x4::CText;

use super::c_api;
use super::faction_apply::{faction_enter, faction_leave};
use super::state::{STATE, count};
use super::types::SLOTS_U32;

/// A replayed call of slot k: true inside slot k's scope now (call_leave after the call), false refused
/// (mpp_call_enter).
pub fn call_enter(k: u32) -> bool {
    if c_api::armed() == 0
        || !(2..=SLOTS_U32).contains(&k)
        || c_api::slot_player(k).is_null()
        || c_api::scope_slot() != 0
        || c_api::slot_scope_begin(k, CText::of(c"mission_call")) == 0
    {
        count(&STATE.counts.call_refused);
        return false;
    }
    faction_enter(k);
    count(&STATE.counts.calls);
    true
}

/// The call is over: its scope and faction close, and every per-call state is reset (mpp_call_leave).
pub fn call_leave(k: u32) -> bool {
    STATE.generating.set(0);
    STATE.depth.set(0);
    STATE.story_slot.set(0);
    STATE.story_key.set(0);
    STATE.story_missed.set(0);
    faction_leave(k); // the call's own; a frame's inside it closed with that frame
    if c_api::scope_slot() != k || c_api::slot_leave(k) == 0 {
        count(&STATE.counts.leave_failed);
        return false;
    }
    true
}
