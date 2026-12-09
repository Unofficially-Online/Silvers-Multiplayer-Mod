//! The input records: applied ones from own_predict's ring, pending ones of the own slot, the one this frame's
//! dispatch is building, and the held controls they fold to.
use super::c_api;
use super::state::STATE;
use super::types::{Held, RECORD_RING, Record};

/// Whether input `id` is held in `held` (othr_held_state).
pub fn held_state(held: &Held, id: u32) -> bool {
    let i = c_api::state_index(id);
    i >= 0 && held.state[i as usize] != 0
}

/// The held controls after the records applied up to `tick`: a copy from the stored fold (othr_held_at).
pub fn held_at(slot: u32, tick: u64) -> Held {
    let mut held = STATE.model.held.get();
    let mut from = STATE.model.held_tick.get();
    if from == 0 || tick < from || tick - from > RECORD_RING / 2 {
        held = Held::ZEROED;
        from = if tick != 0 { tick - 1 } else { 0 };
    }
    let mut t = from.wrapping_add(1);
    while t <= tick {
        let mut record = Record::ZEROED;
        if c_api::record_applied_into(slot, t, &mut record) {
            c_api::fold(&mut held, &record);
        }
        t = t.wrapping_add(1);
    }
    held
}

/// The record that applies at `t` (> `now`) for the own slot; for the newest tick, the one this frame's dispatch is
/// building when the capture has not run yet (othr_record_pending).
pub fn record_pending(slot: u32, t: u64, now: u64, record: &mut Record) -> bool {
    c_api::record_pending_into(slot, t, record) || c_api::record_building(slot, t, now, record)
}

/// The record of `t`: applied up to `now`, pending after (othr_record).
pub fn record(slot: u32, t: u64, now: u64, record: &mut Record) -> bool {
    if t <= now { c_api::record_applied_into(slot, t, record) } else { record_pending(slot, t, now, record) }
}
