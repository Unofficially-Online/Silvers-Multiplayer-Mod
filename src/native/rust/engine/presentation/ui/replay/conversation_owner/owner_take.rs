//! Ownership: the replayed start or answer takes the conversation for its slot, the probe's frame releases it
//! (the manager went idle again) or lets it expire (nothing started within the hold); who may answer; whose
//! screen shows it. The same on every client: the apply and the frame run in lockstep.
use core::ffi::c_int;

use super::c_api;
use super::state::{STATE, bump};
use super::types::IDLE;

/// The manager is idle and holds no conversation (cvo_idle; no reader: not idle).
pub fn manager_idle() -> bool {
    let mut state: c_int = -1;
    let mut current: c_int = 0;
    match STATE.state_reader.get() {
        Some(reader) => reader(&mut state, &mut current) != 0 && state == IDLE && current == 0,
        None => false,
    }
}

/// Once per tick, the probe's frame: the owner of now, 0 nobody (cvo_frame).
pub fn frame(tick: u64) -> u32 {
    if STATE.armed.get() == 0 || STATE.owner.get() == 0 {
        return 0;
    }
    if !manager_idle() {
        STATE.owner_left_idle.set(1);
        return STATE.owner.get();
    }
    if STATE.owner_left_idle.get() != 0 {
        if STATE.ends_on.get() != 0 {
            // Its finished event comes in the next pass of due events.
            STATE.ended.set(STATE.owner.get());
            STATE.ended_tick.set(tick);
        }
        STATE.owner.set(0);
        STATE.owner_left_idle.set(0);
        bump(&STATE.released);
    } else if tick > STATE.owner_tick.get().wrapping_add(u64::from(STATE.owner_grace.get())) {
        STATE.owner.set(0);
        bump(&STATE.expired);
    }
    STATE.owner.get()
}

/// The apply of slot's replayed start (hold GRACE) or answer (ANSWER_GRACE): true the conversation is slot's,
/// false busy; the same on every client (cvo_take_for).
pub fn take_for(slot: u32, tick: u64, grace: u32) -> bool {
    if STATE.armed.get() == 0 || slot < 1 || slot > c_api::player_slots() {
        return false;
    }
    // Its own again, nothing started yet: C asks the manager last.
    if STATE.owner.get() == slot && STATE.owner_left_idle.get() == 0 && manager_idle() {
        STATE.owner_tick.set(tick);
        STATE.owner_grace.set(grace);
        bump(&STATE.again);
        return true;
    }
    if STATE.owner.get() != 0 || !manager_idle() {
        bump(&STATE.busy);
        return false;
    }
    STATE.owner.set(slot);
    STATE.owner_tick.set(tick);
    STATE.owner_left_idle.set(0);
    STATE.owner_grace.set(grace);
    bump(&STATE.taken);
    true
}

/// The conversation's owner slot, 0 nobody or not armed: whose client shows its picture (cvo_owner_now).
pub fn owner_now() -> u32 {
    if STATE.armed.get() != 0 { STATE.owner.get() } else { 0 }
}

/// May slot answer the conversation of now? Its owner may; slot 1 also when nobody owns it (MD started it)
/// (cvo_may).
pub fn may(slot: u32) -> bool {
    if STATE.armed.get() == 0 {
        return slot == 1;
    }
    let owner = STATE.owner.get();
    if if owner != 0 { owner == slot } else { slot == 1 } {
        return true;
    }
    bump(&STATE.refused);
    false
}

/// This client shows nothing of the conversation of now: it has an owner, and the owner is another slot
/// (cvo_foreign).
pub fn foreign() -> bool {
    STATE.armed.get() != 0 && STATE.owner.get() != 0 && STATE.owner.get() != c_api::own_slot()
}
