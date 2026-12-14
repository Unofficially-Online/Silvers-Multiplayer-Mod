//! What death keeps: the fixture's records and counters (the UI thread), the install switches (boot and
//! stop), 'all' and its counters (interlocked, as C changes them), failures also on an unwind (interlocked),
//! the keyed death rows (the UI thread) and the wreck clock rows (any thread; their count interlocked).
use x4::{AtomicI32, AtomicI64, AtomicU64, Cell};

use super::types::{ACTOR_CAPACITY, ALL_ROWS, AllRowCells, EVENTS, EventCells, WRECK_ROWS, WreckRowCells};

/// The module's state.
#[repr(C, align(16))]
pub struct State {
    /// The fixture's kills in order (gate.death(i)), while not in play mode.
    pub events: [EventCells; EVENTS],
    /// The record a kill uses when the table is full or in play mode (C's function-local `static scratch`).
    pub scratch: EventCells,
    /// Each fixture actor's kills, by actor slot.
    pub actor_calls: [Cell<u64>; ACTOR_CAPACITY],
    /// Kills run on a keyed word (fixture and 'all').
    pub calls: Cell<u64>,
    /// Threads without a word, kills with a non-finite time, unwound listeners (stop 50).
    pub failures: AtomicU64,
    /// Records in `events`.
    pub event_count: Cell<u32>,
    /// Fixture kills not recorded: the table was full.
    pub dropped: Cell<u64>,
    /// 1 while a small or extra-large entry holds death_listener.
    pub installed: Cell<i32>,
    /// 1 once the stop put X4's listener back in every entry we held.
    pub restored: Cell<i32>,
    /// 1: fixture actors keyed (boot option bit 26).
    pub seeded: Cell<i32>,
    /// Bit 0 the small entry, 1 the extra-large, 2 the medium, 3 the large: ours.
    pub owned_slots: Cell<u32>,
    /// 1 while 'all' keys every ship (C's `volatile LONG death_all`).
    pub all: AtomicI32,
    /// 'all' kills run on a keyed word.
    pub all_keyed: AtomicI64,
    /// 'all' kills run as X4's (no key, another thread, no word).
    pub all_unkeyed: AtomicI64,
    /// The keyed-death rows (a ring).
    pub all_ring: [AllRowCells; ALL_ROWS as usize],
    /// Keyed-death rows written.
    pub all_row_count: Cell<u64>,
    /// The wreck clock rows (a ring).
    pub wreck_ring: [WreckRowCells; WRECK_ROWS as usize],
    /// Wreck clock rows taken (interlocked: any thread).
    pub wreck_count: AtomicI64,
    /// The wreck clock's first tick.
    pub wreck_first: Cell<u64>,
    /// The wreck clock's last tick (0: off).
    pub wreck_last: Cell<u64>,
    /// 1 while the wreck controller's pose entry holds wreck_clock_pose.
    pub wreck_installed: Cell<i32>,
}

/// The one state.
pub static STATE: State = State {
    events: [const { EventCells::new() }; EVENTS],
    scratch: EventCells::new(),
    actor_calls: [const { Cell::new(0) }; ACTOR_CAPACITY],
    calls: Cell::new(0),
    failures: AtomicU64::new(0),
    event_count: Cell::new(0),
    dropped: Cell::new(0),
    installed: Cell::new(0),
    restored: Cell::new(0),
    seeded: Cell::new(0),
    owned_slots: Cell::new(0),
    all: AtomicI32::new(0),
    all_keyed: AtomicI64::new(0),
    all_unkeyed: AtomicI64::new(0),
    all_ring: [const { AllRowCells::new() }; ALL_ROWS as usize],
    all_row_count: Cell::new(0),
    wreck_ring: [const { WreckRowCells::new() }; WRECK_ROWS as usize],
    wreck_count: AtomicI64::new(0),
    wreck_first: Cell::new(0),
    wreck_last: Cell::new(0),
    wreck_installed: Cell::new(0),
};
