//! The schedule's answers (tools/dev/native_gate_adaptive.py Schedule): a proposal sealed at tick c applies at
//! c + lag(c); a lowered lag makes the ticks before its start quiet. Only the newest LOOK entries are looked at.
use super::state::STATE;
use super::types::{ENTRIES, Entry, LOOK};

/// The schedule entry of epoch i+1 (C's adapt_e(i): slot i % ENTRIES).
pub fn entry(i: u32) -> Entry {
    STATE.entries.at((i % ENTRIES) as usize)
}

/// Writes the schedule entry of epoch i+1 (C's `*adapt_e(i) = e`).
pub fn set_entry(i: u32, e: Entry) {
    STATE.entries.set_at((i % ENTRIES) as usize, e);
}

/// The oldest entry a tick near now can be governed by (C's adapt_e0).
fn first_looked() -> u32 {
    let epoch = STATE.epoch.get();
    epoch.saturating_sub(LOOK)
}

/// The lag of proposal tick c (C's adapt_lag): the newest looked-at entry starting at or before c.
pub fn lag_of(c: u64) -> u32 {
    let first = first_looked();
    let mut lag = entry(first).lag;
    for i in first + 1..STATE.epoch.get() {
        if entry(i).start <= c {
            lag = entry(i).lag;
        }
    }
    lag
}

/// Does this proposal fall inside the gap before a shorter lag takes effect?
fn quiet_before(c: u64, before: u32, lag: u32, start: u64) -> bool {
    lag < before && c < start && c.wrapping_add(u64::from(before - lag)) >= start
}

/// Only proposals inside the shortened interval should carry events over to the next record.
#[test]
fn a_shorter_delay_keeps_events_until_the_next_record() {
    assert!(!quiet_before(4991, 7, 6, 4993));
    assert!(quiet_before(4992, 7, 6, 4993));
    assert!(!quiet_before(4993, 7, 6, 4993));
    assert!(!quiet_before(4992, 6, 7, 4993));
}

/// Whether proposal tick c is quiet (C's adapt_quiet): before a lowered lag's start by less than the drop.
pub fn is_quiet(c: u64) -> bool {
    for i in first_looked() + 1..STATE.epoch.get() {
        let before = entry(i - 1).lag;
        let e = entry(i);
        if quiet_before(c, before, e.lag, e.start) {
            return true;
        }
    }
    false
}

/// The next proposal tick after c that is not quiet (C's adapt_next_source).
pub fn next_source(c: u64) -> u64 {
    let mut c = c.wrapping_add(1);
    while is_quiet(c) {
        c = c.wrapping_add(1);
    }
    c
}

/// The earliest proposal tick entry i changes: its start, or its first quiet tick; 0 for the plan (C's
/// adapt_first_affected).
pub fn first_affected(i: u32) -> u64 {
    if i == 0 {
        return 0;
    }
    let before = entry(i - 1).lag;
    let e = entry(i);
    e.start.wrapping_sub(if e.lag < before { u64::from(before - e.lag) } else { 0 })
}
