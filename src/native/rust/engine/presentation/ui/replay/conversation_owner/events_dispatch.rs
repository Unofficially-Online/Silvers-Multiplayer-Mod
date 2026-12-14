//! One conversation event to one listener, inside the owner's scope with the generation open: MD's conversation
//! cues then see that player, and the instances they make are that player's. X4 calls it on the UI thread
//! through the four event vtables' dispatch slot (the wrappers cvo_dispatch_0..3).
use x4::c::Opaque;
use x4::os;

use super::c_api;
use super::state::{STATE, bump};
use super::types::{ENDED, FINISHED};

/// Event `i` dispatched in its owner's scope; X4's dispatch answers (cvo_dispatch).
pub fn dispatch(i: usize, event: Opaque, listener: Opaque, source: Opaque, time: f64) -> u64 {
    let armed = STATE.armed.get() != 0;
    let mut k = if armed { STATE.owner.get() } else { 0 };
    let mut entered = false;
    let mut opened = false;
    let ended = STATE.ended.get();
    // The ended one: X4 delivers its finished event a pass late.
    if armed
        && STATE.ends_on.get() != 0
        && i == FINISHED
        && ended != 0
        && c_api::issued() <= STATE.ended_tick.get().wrapping_add(ENDED)
    {
        k = ended;
        bump(&STATE.ended_dispatches);
    }
    bump(&STATE.dispatches);
    if k >= 2 && os::thread_id() == c_api::ui_thread() {
        let scope = c_api::scope_slot();
        if scope == k {
            bump(&STATE.inside);
            if !c_api::missions_generating() {
                opened = c_api::missions_generate(k);
            }
        } else if scope == 0 && c_api::missions_enter(k) {
            entered = true;
            bump(&STATE.scoped);
            c_api::missions_generate(k);
        } else {
            bump(&STATE.unscoped);
        }
    }
    let original = STATE.original.get()[i].expect("cvo_original");
    let result = original(event, listener, source, time);
    if entered {
        if !c_api::missions_leave(k) {
            bump(&STATE.leave_failed);
        }
    } else if opened {
        c_api::missions_generate(0);
    }
    result
}
