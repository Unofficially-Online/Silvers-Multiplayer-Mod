//! A permit's entry against the entries held (receive time, the main thread).
use core::ffi::c_uint;

use x4::CText;

use super::c_api::{tick_hz, tick_hz_valid};
use super::state::{STATE, held, hold};
use super::types::{Entry, RING, STOP_REASON};

/// Stops the session with `why` (TRATE_STOP_REASON).
fn stop(why: CText) -> c_uint {
    STATE.why.set(why);
    STOP_REASON
}

/// Checks a permit's entry (`completed`: the last step this client ran): 0 when held or adopted, else the stop
/// reason with `why` set (C's trate_note).
pub fn note(entry: &Entry, completed: u64) -> c_uint {
    if entry.epoch == 0 {
        return 0;
    }
    if STATE.armed.get() == 0 {
        return stop(CText::of(c"not_armed"));
    }
    if !tick_hz_valid(entry.hz)
        || entry.hz < STATE.min_hz.get()
        || entry.hz > STATE.max_hz.get()
        || entry.start == 0
    {
        return stop(CText::of(c"entry_invalid"));
    }
    STATE.entries_seen.bump();
    if entry.epoch <= STATE.epoch.get() && STATE.fresh.get() == 0 {
        return check_copy(entry);
    }
    if STATE.fresh.get() != 0 {
        STATE.fresh.set(0);
        if entry.start <= completed {
            // In force at the joiner's first step: it must be the rate its package holds.
            if entry.hz != tick_hz() {
                return stop(CText::of(c"join_rate"));
            }
            hold(*entry);
            STATE.epoch.set(entry.epoch);
            STATE.pending.set(0);
            return 0;
        }
    } else {
        if entry.epoch != STATE.epoch.get().wrapping_add(1) {
            return stop(CText::of(c"epoch"));
        }
        if STATE.pending.get() != 0 {
            return stop(CText::of(c"in_flight"));
        }
        if entry.start <= completed {
            return stop(CText::of(c"entry_late"));
        }
    }
    hold(*entry);
    STATE.epoch.set(entry.epoch);
    STATE.pending.set(1);
    0
}

/// An older permit's copy of an entry already held: equal to the ring's, or the stop (the ring keeps RING epochs).
fn check_copy(entry: &Entry) -> c_uint {
    if STATE.epoch.get() - entry.epoch < RING as u64 {
        let kept = held(entry.epoch);
        if kept.epoch != entry.epoch {
            return 0; // a joiner never held it (its first entry was a later one)
        }
        if kept.start != entry.start || kept.hz != entry.hz {
            return stop(CText::of(c"entry_copy"));
        }
        STATE.copies.bump();
    }
    0
}
