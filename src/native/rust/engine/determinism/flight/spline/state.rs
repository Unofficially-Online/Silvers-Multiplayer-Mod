//! Shared spline state. Boot installs and stop restores the hooks. The UI arms the join for all ships.
//! C tests and gate users access the same variables through c_api.rs.
use x4::{AtomicU64, Flag};

use super::types::{ACTOR_SLOTS, Sample};

/// The counters of one kind of wait (C's three counters passed to spline_join_core by pointer).
#[repr(C)]
pub struct JoinCounters {
    /// Waits for a pending request.
    pub joins: AtomicU64,
    /// Of them, the ones that found it unpublished and had to wait.
    pub waits: AtomicU64,
    /// Of those, the ones that ran out of time.
    pub timeouts: AtomicU64,
}

impl JoinCounters {
    /// All zero.
    pub const fn zero() -> Self {
        Self { joins: AtomicU64::new(0), waits: AtomicU64::new(0), timeouts: AtomicU64::new(0) }
    }
}

/// The module's state.
#[repr(C, align(16))]
pub struct State {
    /// Each fixture ship's last update, by actor number - 1.
    pub samples: [Sample; ACTOR_SLOTS],
    /// The vtable entry leads to our hook.
    pub installed: Flag,
    /// The stop put X4's entry back.
    pub restored: Flag,
    /// Boot option bit 34: fresh obstacle geometry before each fixture update.
    pub refresh: Flag,
    /// Boot option bit 35: a fixture's update waits for its published route.
    pub join: Flag,
    /// Fixture updates run.
    pub calls: AtomicU64,
    /// Failed reads and waits; one stops the gate (stop 58).
    pub failures: AtomicU64,
    /// Fixture updates that got fresh obstacle geometry.
    pub refreshes: AtomicU64,
    /// The fixture updates' waits.
    pub fixture: JoinCounters,
    /// gate.spline_join_all armed: every update of an admitted frame waits.
    pub join_all: Flag,
    /// The other updates' waits.
    pub all: JoinCounters,
    /// The other updates' failed waits.
    pub all_failures: AtomicU64,
}

/// The one state.
pub static STATE: State = State {
    samples: [const { Sample::zero() }; ACTOR_SLOTS],
    installed: Flag::new(false),
    restored: Flag::new(false),
    refresh: Flag::new(false),
    join: Flag::new(false),
    calls: AtomicU64::new(0),
    failures: AtomicU64::new(0),
    refreshes: AtomicU64::new(0),
    fixture: JoinCounters::zero(),
    join_all: Flag::new(false),
    all: JoinCounters::zero(),
    all_failures: AtomicU64::new(0),
};
