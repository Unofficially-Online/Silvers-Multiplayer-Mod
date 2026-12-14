//! Each slot's held inputs (C: pilot_stock/held.h): the last replayed value of every replayable state and range,
//! kept from the replay itself, so the same on every client. A dropped slot's first silent tick replays them
//! released, then X4's STOP action (the occupied ship's engine target to 0): its ship comes to rest under flight
//! assist.
use core::sync::atomic::Ordering;

use super::c_api::{PILOT_SLOTS, delay, drop_from, from, slot_absent, slot_dropped, until};
use super::state::STATE;
use super::types::{ACTION_STOP, EVENTS_MAX, Event, KIND_ACTION, KIND_RANGE, KIND_STATE, Record};
use super::verdict_decide::{REPLAY_RANGES, REPLAY_STATES};

/// Whether `slot` is a player slot 1..N.
fn is_slot(slot: u32) -> bool {
    (1..=PILOT_SLOTS as u32).contains(&slot)
}

/// Keeps a replayed state or range of player slot `slot` (C: pstk_hold).
pub fn hold(slot: u32, x: &Event) {
    if !is_slot(slot) {
        return;
    }
    let row = slot as usize - 1;
    if x.kind == KIND_STATE {
        for (i, &id) in REPLAY_STATES.iter().enumerate() {
            if id == x.id {
                STATE.held_states.set_at2(row, i, x.value);
            }
        }
    } else if x.kind == KIND_RANGE {
        for (i, &id) in REPLAY_RANGES.iter().enumerate() {
            if id == x.id {
                STATE.held_ranges.set_at2(row, i, x.value);
            }
        }
    }
}

/// One event of a release record (C's compound literal).
fn event(kind: u8, id: u16) -> Event {
    Event { kind, pad: 0, id, value: 0 }
}

/// Player slot `slot`'s release record into `r`: its held states and ranges back to 0, then STOP; its tables
/// cleared; the event count (C: pstk_release_record).
pub fn release_record(slot: u32, r: &mut Record) -> u32 {
    *r = Record::default(); // C's memset
    if !is_slot(slot) {
        return 0;
    }
    let row = slot as usize - 1;
    for (i, &id) in REPLAY_STATES.iter().enumerate() {
        if r.count as usize + 1 >= EVENTS_MAX {
            break;
        }
        if STATE.held_states.at2(row, i) != 0 {
            r.events[r.count as usize] = event(KIND_STATE, id);
            r.count += 1;
        }
    }
    for (i, &id) in REPLAY_RANGES.iter().enumerate() {
        if r.count as usize + 1 >= EVENTS_MAX {
            break;
        }
        if STATE.held_ranges.at2(row, i) != 0 {
            r.events[r.count as usize] = event(KIND_RANGE, id);
            r.count += 1;
        }
    }
    r.events[r.count as usize] = event(KIND_ACTION, ACTION_STOP);
    r.count += 1;
    for i in 0..REPLAY_STATES.len() {
        STATE.held_states.set_at2(row, i, 0);
    }
    for i in 0..REPLAY_RANGES.len() {
        STATE.held_ranges.set_at2(row, i, 0);
    }
    STATE.releases.fetch_add(1, Ordering::SeqCst);
    STATE.released_events.fetch_add(i64::from(r.count), Ordering::SeqCst);
    r.count
}

/// Whether `tick` is player slot `slot`'s first silent tick after its drop or after an ABORT of an absent or
/// rejoinable slot: its record of tick - delay is the first it lacks (C: pstk_release_due).
pub fn release_due(slot: u32, tick: u64) -> bool {
    let delay = u64::from(delay());
    if tick < delay || !is_slot(slot) {
        return false;
    }
    let c = tick - delay;
    let row = slot as usize - 1;
    if slot_dropped(slot, c) {
        return c == drop_from(row);
    }
    slot_absent(slot) && until(row) != u64::MAX && c == until(row) && from(row) < c
}
