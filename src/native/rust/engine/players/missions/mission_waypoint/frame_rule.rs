//! The frame rule and the property's call (C's amw_frame_slot, amw_dispatch, amw_record).
use x4::Ordering;
use x4::c::Opaque;

use super::c_api;
use super::state::{ANSWER, STATE};
use super::types::{LAST_SLOT, RECORD_FN, RECORD_WAYPOINT, RecordFn};

/// The frame's player: 0 not a simulation script frame (X4's own record), else the slot whose waypoint
/// answers: slot k inside slot k's scope, else slot 1; 0 before the slot's first refresh.
fn frame_slot() -> u32 {
    let test = STATE.tests.frame.get();
    if test >= 0 {
        return test as u32;
    }
    if STATE.installed.get() == 0 || !c_api::frame_open() {
        return 0;
    }
    let scope = c_api::scope_slot();
    let s = if (2..=LAST_SLOT).contains(&scope) { scope } else { 1 };
    // Before the slot's first refresh (a session of one player: never) X4's own record.
    if STATE.known.at(s as usize) != 0 { s } else { 0 }
}

/// Called by X4 through the page (frame thread): slot k's simulation waypoint in a record of the reader's
/// shape, NULL when it has none; outside a simulation script frame X4's own record.
pub fn record(manager: Opaque) -> Opaque {
    let counts = &STATE.counts;
    let s = frame_slot();
    if s == 0 {
        counts.native.fetch_add(1, Ordering::SeqCst);
        let original = STATE.tests.original.get().unwrap_or_else(|| RECORD_FN.as_c_fn::<RecordFn>());
        return original(manager);
    }
    counts.answered.fetch_add(1, Ordering::SeqCst);
    let id = if s <= LAST_SLOT { STATE.id.at(s as usize) } else { 0 };
    if id == 0 {
        counts.none.fetch_add(1, Ordering::SeqCst);
        return Opaque::of_value(0);
    }
    let answer = ANSWER.bytes_mut();
    answer.fill(0);
    answer[..4].copy_from_slice(&1u32.to_le_bytes());
    answer[RECORD_WAYPOINT..RECORD_WAYPOINT + 8].copy_from_slice(&id.to_le_bytes());
    Opaque::of_value(ANSWER.as_ptr() as usize)
}
