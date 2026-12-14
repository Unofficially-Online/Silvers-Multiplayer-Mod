//! What the radar hook keeps. The rows, their count and the counters are written on the UI thread (the hook
//! refuses other threads before a row); radar_failures is interlocked; the flags are written at the boot and
//! the stop. C-named fields are test-visible.
use x4::{AtomicI64, Cell, Flag};

use super::types::{LIMIT, RadarEvent};

/// The rows, the counters and the install (C's radar.h statics).
#[repr(C, align(16))]
pub struct State {
    /// The rows since the last drain (C's radar_events).
    pub events: Cell<[RadarEvent; LIMIT]>,
    /// Rows in `events` (C's radar_event_count).
    pub event_count: Cell<u32>,
    /// Events of fixture actors on the UI thread (C's radar_calls).
    pub calls: Cell<u64>,
    /// Events on another thread and faults of X4's handler (C's radar_failures; stop 60; interlocked).
    pub failures: AtomicI64,
    /// Rows lost to a full table (C's radar_dropped).
    pub dropped: Cell<u64>,
    /// Rows lost to an unreadable script name or source (C's radar_unreadable).
    pub unreadable: Cell<u64>,
    /// The vtable entry names our hook (C's radar_installed).
    pub installed: Flag,
    /// The last restore put X4's handler back (C's radar_restored).
    pub restored: Flag,
}

/// The one state.
pub static STATE: State = State {
    events: Cell::new([RadarEvent::ZERO; LIMIT]),
    event_count: Cell::new(0),
    calls: Cell::new(0),
    failures: AtomicI64::new(0),
    dropped: Cell::new(0),
    unreadable: Cell::new(0),
    installed: Flag::new(false),
    restored: Flag::new(false),
};
