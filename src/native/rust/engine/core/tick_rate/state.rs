//! What the dynamic step rate keeps. The main thread (the gate's step) writes and reads everything; the arming
//! (configure, test configure, reset) runs on the UI thread before the start, the status and Lua reads there
//! without a lock (as C).
use core::ffi::{c_int, c_uint};

use x4::{CText, Cell};

use super::c_api::WriteDtFn;
use super::types::{Entry, RING};

/// The module's state.
#[repr(C, align(16))]
pub struct State {
    /// 1 once gate.tick_dynamic(min, max) armed it (configure; read by the gate and the hot join).
    pub armed: Cell<c_int>,
    /// The lowest rate an entry may set (configure).
    pub min_hz: Cell<c_uint>,
    /// The highest rate an entry may set (configure).
    pub max_hz: Cell<c_uint>,
    /// The entries held, epoch e in slot e % RING (note).
    pub ring: Cell<[Entry; RING]>,
    /// The newest entry held (0: none, the configured rate; note).
    pub epoch: Cell<u64>,
    /// 1 while the newest entry is not applied yet (note sets, step clears).
    pub pending: Cell<c_int>,
    /// 1 on a hot joiner until its first entry: that one may have any epoch (set by the hot join).
    pub fresh: Cell<c_int>,
    /// Rate switches applied (step).
    pub switches: Cell<u64>,
    /// The step of the last switch (step).
    pub last_tick: Cell<u64>,
    /// Permit entries checked against the ring (note).
    pub entries_seen: Cell<u64>,
    /// Older permits' copies of an entry found equal to the held one (note).
    pub copies: Cell<u64>,
    /// The rate before the last switch (step).
    pub last_from: Cell<c_uint>,
    /// The rate the last switch set (step).
    pub last_to: Cell<c_uint>,
    /// The lowest rate run since arming (configure, step).
    pub hz_lo: Cell<c_uint>,
    /// The highest rate run since arming (configure, step).
    pub hz_hi: Cell<c_uint>,
    /// Why the module stopped the session, "none" before (note, step).
    pub why: Cell<CText>,
    /// The platform's dt write: true when X4's dt word holds 1/hz (set by the Lua method; NULL in tests).
    pub write_dt: Cell<Option<WriteDtFn>>,
    /// The performance counter at the last step's start (load_note).
    pub load_last: Cell<i64>,
    /// The performance counter when the report window opened (load_note, load_report).
    pub load_since: Cell<i64>,
    /// Busy microseconds of the window's steps (load_note).
    pub load_sum_us: Cell<u64>,
    /// Steps in the window (load_note).
    pub load_n: Cell<u64>,
    /// The busiest step of the window in microseconds (load_note).
    pub load_max_us: Cell<u64>,
    /// Load reports written (load_report).
    pub load_reports: Cell<u64>,
    /// Step periods counted as stalls (load_note).
    pub load_stalls: Cell<u64>,
    /// The session clock in millionths of a start-rate step (count).
    pub units: Cell<u64>,
    /// The test load's hold per step in milliseconds (test configure).
    pub test_ms: Cell<c_uint>,
    /// The test load's first step (test configure).
    pub test_from: Cell<u64>,
    /// The step after the test load's last (test configure).
    pub test_to: Cell<u64>,
    /// Steps the test load held (counted by the gate).
    pub test_steps: Cell<u64>,
}

/// The module's state (C's trate_* statics).
pub static STATE: State = State {
    armed: Cell::new(0),
    min_hz: Cell::new(0),
    max_hz: Cell::new(0),
    ring: Cell::new([Entry::EMPTY; RING]),
    epoch: Cell::new(0),
    pending: Cell::new(0),
    fresh: Cell::new(0),
    switches: Cell::new(0),
    last_tick: Cell::new(0),
    entries_seen: Cell::new(0),
    copies: Cell::new(0),
    last_from: Cell::new(0),
    last_to: Cell::new(0),
    hz_lo: Cell::new(0),
    hz_hi: Cell::new(0),
    why: Cell::new(CText::of(c"none")),
    write_dt: Cell::new(None),
    load_last: Cell::new(0),
    load_since: Cell::new(0),
    load_sum_us: Cell::new(0),
    load_n: Cell::new(0),
    load_max_us: Cell::new(0),
    load_reports: Cell::new(0),
    load_stalls: Cell::new(0),
    units: Cell::new(0),
    test_ms: Cell::new(0),
    test_from: Cell::new(0),
    test_to: Cell::new(0),
    test_steps: Cell::new(0),
};

/// The entry in the ring slot of `epoch`.
pub fn held(epoch: u64) -> Entry {
    STATE.ring.at((epoch % RING as u64) as usize)
}

/// Stores `entry` in its epoch's ring slot.
pub fn hold(entry: Entry) {
    STATE.ring.set_at((entry.epoch % RING as u64) as usize, entry);
}
