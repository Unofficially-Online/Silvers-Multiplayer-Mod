//! Whether a new schedule entry may follow the entries held (Schedule.valid). The pilot delay is above the lag, or
//! with native_gate_pilot_early (players/input/pilot_early.h) at least the lag; the shipped gate always builds
//! with the pilot modules (ADAPT_WITH_PILOT).
use super::c_api::{pearly_ready, pilot_early, pilot_wire_armed, predict_armed};
use super::schedule_resolve::entry;
use super::state::STATE;
use super::types::{ENTRIES, EPOCH_MAX, Entry, PILOT_MAX};

/// The smallest pilot delay an entry of `lag` may carry (C's adapt_pilot_min).
fn pilot_min(lag: u32) -> u32 {
    if pilot_early() { lag } else { lag.wrapping_add(1) }
}

/// Whether the pilot delay may change with the lag: it follows the step rate (C's adapt_may_follow).
fn may_follow(before: &Entry, e: &Entry) -> bool {
    pilot_early()
        && before.pilot == before.lag
        && e.pilot == e.lag
        && pilot_wire_armed()
        && !predict_armed()
        && pearly_ready()
}

/// Whether `e` may become the next entry (C's adapt_entry_valid).
pub fn entry_valid(e: &Entry) -> bool {
    if e.lag < 1
        || e.lag > STATE.kmax.get().wrapping_add(1)
        || e.pilot < pilot_min(e.lag)
        || e.pilot > PILOT_MAX
    {
        return false;
    }
    let epoch = STATE.epoch.get();
    if epoch == 0 {
        return e.start == 0;
    }
    let p = entry(epoch - 1);
    if e.lag == p.lag {
        return false;
    }
    if e.pilot != p.pilot {
        if epoch >= EPOCH_MAX || !may_follow(&p, e) {
            return false;
        }
    } else if epoch >= ENTRIES {
        return false;
    }
    let quiet = if p.lag > e.lag { u64::from(p.lag - e.lag) } else { 0 };
    e.start > p.start.wrapping_add(quiet)
}
