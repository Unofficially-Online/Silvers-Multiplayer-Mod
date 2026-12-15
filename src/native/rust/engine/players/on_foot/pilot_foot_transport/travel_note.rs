//! The noted travels: a slot's "Travel to" is noted at the apply (UI thread, before X4's export runs) and taken by
//! the event's dispatch (main thread). Slot 1 is noted too, so its own event is not taken for a slot's that goes to
//! the same place. A second player's record also keeps the booth doors its press locked (ui_compslot's
//! c_kept_booth.h), held closed in every player's door pass until the transition takes the note.
use x4::Address;

use super::c_api;
use super::state::STATE;
use super::types::{DOOR_TICKS, Wait};

/// This slot travels to the target with that runtime ID: a free or stale record, else the oldest, written whole
/// (its doors cleared); the record, None when nothing is noted (pftr_note).
pub fn note(slot: u32, to: u64) -> Option<&'static Wait> {
    if c_api::installed() == 0 || slot == 0 || to == 0 {
        return None;
    }
    let waits = &STATE.waits;
    let mut at = 0;
    for (i, wait) in waits.iter().enumerate() {
        if wait.slot.get() == 0 || wait.stale(c_api::issued()) {
            at = i;
            break;
        }
        if wait.tick.get() < waits[at].tick.get() {
            at = i; // full: the oldest goes
        }
    }
    let wait = &waits[at];
    wait.clear();
    wait.slot.set(slot);
    wait.to.set(to);
    wait.tick.set(c_api::issued());
    c_api::count_notes();
    Some(wait)
}

/// A locked booth must see nobody nearby until the transition consumes the note; the normal door pass then runs
/// its own closing animation. No lock is left on a player or a saved room (pftr_door_held).
pub fn door_held(component: Address, trigger_at: Address) -> bool {
    let issued = c_api::issued();
    let until = c_api::door_until();
    if c_api::doors_on() == 0
        || c_api::installed() == 0
        || until == 0
        || issued > until
        || component.is_null()
        || trigger_at.is_null()
    {
        return false;
    }
    STATE.waits.iter().any(|wait| {
        if wait.slot.get() < 2 || issued.wrapping_sub(wait.tick.get()) > DOOR_TICKS {
            return false;
        }
        wait.doors.iter().any(|door| {
            door.component.get() == component
                && trigger_at
                    .read::<usize>()
                    .map(Address::new)
                    .is_some_and(|connection| !connection.is_null() && connection == door.connection.get())
        })
    })
}

/// The oldest live noted travel to that target: its slot (0: none), taken (pftr_take).
pub fn take(to: u64) -> u32 {
    let waits = &STATE.waits;
    let mut best: Option<usize> = None;
    for (i, wait) in waits.iter().enumerate() {
        if wait.slot.get() == 0 || wait.to.get() != to || wait.stale(c_api::issued()) {
            continue;
        }
        if best.is_none_or(|b| wait.tick.get() < waits[b].tick.get()) {
            best = Some(i);
        }
    }
    let Some(best) = best else { return 0 };
    let slot = waits[best].slot.get();
    waits[best].slot.set(0);
    slot
}
