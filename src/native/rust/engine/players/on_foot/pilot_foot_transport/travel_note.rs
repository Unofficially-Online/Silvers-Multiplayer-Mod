//! The noted travels: a slot's "Travel to" is noted at the apply (UI thread, before X4's export runs) and taken by
//! the event's dispatch (main thread). Slot 1 is noted too, so its own event is not taken for a slot's that goes to
//! the same place.
use super::c_api;
use super::state::STATE;

/// This slot travels to the target with that runtime ID: a free or stale record, else the oldest (pftr_note).
pub fn note(slot: u32, to: u64) {
    if c_api::installed() == 0 || slot == 0 || to == 0 {
        return;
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
    waits[at].slot.set(slot);
    waits[at].to.set(to);
    waits[at].tick.set(c_api::issued());
    c_api::count_notes();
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
