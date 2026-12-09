//! What navigation upkeep keeps. The samples, counters and first-refresh marks are written by the UI thread in
//! the frame; the install switches by the UI thread at install and restore; failures also on an unwind.
use x4::{AtomicU64, Cell};

use super::types::{ACTOR_CAPACITY, SampleCells};

/// The module's state.
#[repr(C, align(16))]
pub struct State {
    /// Each fixture ship's last update, by slot (actor - 1).
    pub samples: [SampleCells; ACTOR_CAPACITY],
    /// 1 while our hook is in the vtable entry.
    pub installed: Cell<i32>,
    /// 1 when the restore put X4's update back.
    pub restored: Cell<i32>,
    /// 1: fixture ships' updates are keyed (native_gate_nav_rng).
    pub seeded: Cell<i32>,
    /// 1: a fixture ship's first refresh is due at once (native_gate_nav_initial_refresh).
    pub initial_refresh: Cell<i32>,
    /// Per slot: the first refresh has been made due.
    pub initialized: Cell<[u32; ACTOR_CAPACITY]>,
    /// First refreshes made due.
    pub inits: Cell<u32>,
    /// Keyed fixture updates.
    pub calls: Cell<u64>,
    /// Failures: a non-finite time, no thread word (plain, UI thread), an unwound update (interlocked).
    pub failures: AtomicU64,
}

/// The one state.
pub static STATE: State = State {
    samples: [const { SampleCells::new() }; ACTOR_CAPACITY],
    installed: Cell::new(0),
    restored: Cell::new(0),
    seeded: Cell::new(0),
    initial_refresh: Cell::new(0),
    initialized: Cell::new([0; ACTOR_CAPACITY]),
    inits: Cell::new(0),
    calls: Cell::new(0),
    failures: AtomicU64::new(0),
};
