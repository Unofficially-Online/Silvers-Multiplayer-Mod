//! Everything flight keeps, in C's statics' types (gate.c, the registry, the snapshot fixture, creation_rng
//! and the tests read and write them by their C names through c_api.rs). Owners: the UI thread installs and
//! restores (the switches, the constructor's words); a fixture's sample is written by the pathing thread that
//! updates that ship and read by the Lua rows on the UI thread; the counters are interlocked where C's are
//! (any pathing thread). The update's thread-locals (flight_current_model, flight_current_slot) are the C
//! shell's (c_api.rs); the diagnostic's observer stays C's (c_shared.h).
use x4::{AtomicI64, AtomicU64, Cell, Flag};

use super::types::{ACTOR_SLOTS, FAULT_RING, FAULT_SITES, FaultRow, Sample};

/// The module's state (C's flight_* statics).
#[repr(C, align(16))]
pub struct State {
    /// Each fixture ship's steering record, by actor - 1.
    pub samples: [Sample; ACTOR_SLOTS],
    /// The vtable entry leads to our update.
    pub installed: Flag,
    /// The stop put X4's update back.
    pub restored: Flag,
    /// Boot option 8: a fixture's update draws from its keyed stream.
    pub seeded: Flag,
    /// Boot option 16: never the cheap update.
    pub full: Flag,
    /// Fresh obstacle geometry before each fixture update.
    pub avoidance_refresh: Flag,
    /// Keyed constructor angles for fixtures, wander start for all.
    pub initial: Flag,
    /// Fixture updates run (interlocked).
    pub calls: AtomicU64,
    /// Fatal faults (interlocked); one stops the gate (stop 55).
    pub failures: AtomicU64,
    /// Obstacle times reset before a fixture update (interlocked).
    pub refreshes: AtomicU64,
    /// Constructor angles drawn (interlocked).
    pub inits: AtomicU64,
    /// Obstacle lists longer than the copy holds (interlocked).
    pub avoidance_truncated: AtomicU64,
    /// Every Steering update at entry, and a fixture's at exit (interlocked).
    pub steer_seq: AtomicI64,
    /// The constructor's first eight bytes as X4 has them.
    pub ctor_original_word: Cell<u64>,
    /// The same with our jump.
    pub ctor_patched_word: Cell<u64>,
    /// Fixture constructions observed (interlocked).
    pub ctor_calls: AtomicU64,
    /// Registrations that drew the constructor angles.
    pub registration_inits: Cell<u64>,
    /// The constructor's jump is in.
    pub ctor_installed: Flag,
    /// The stop put the constructor's bytes back.
    pub ctor_restored: Flag,
    /// The fault rows.
    pub fault_ring: [FaultRow; FAULT_RING],
    /// Faults per site (interlocked).
    pub fault_counts: [AtomicI64; FAULT_SITES],
    /// Rows taken from the ring (interlocked).
    pub fault_rows: AtomicI64,
    /// Steering models whose wander started straight ahead (interlocked).
    pub wander_starts: AtomicI64,
    /// Hot joiners' models registered without a draw.
    pub registration_kept: Cell<u32>,
}

/// The one instance.
pub static STATE: State = State {
    samples: [const { Sample::zero() }; ACTOR_SLOTS],
    installed: Flag::new(false),
    restored: Flag::new(false),
    seeded: Flag::new(false),
    full: Flag::new(false),
    avoidance_refresh: Flag::new(false),
    initial: Flag::new(false),
    calls: AtomicU64::new(0),
    failures: AtomicU64::new(0),
    refreshes: AtomicU64::new(0),
    inits: AtomicU64::new(0),
    avoidance_truncated: AtomicU64::new(0),
    steer_seq: AtomicI64::new(0),
    ctor_original_word: Cell::new(0),
    ctor_patched_word: Cell::new(0),
    ctor_calls: AtomicU64::new(0),
    registration_inits: Cell::new(0),
    ctor_installed: Flag::new(false),
    ctor_restored: Flag::new(false),
    fault_ring: [const { FaultRow::zero() }; FAULT_RING],
    fault_counts: [const { AtomicI64::new(0) }; FAULT_SITES],
    fault_rows: AtomicI64::new(0),
    wander_starts: AtomicI64::new(0),
    registration_kept: Cell::new(0),
};

/// Fixture actor `actor` (1-based)'s sample.
pub fn sample(actor: u32) -> &'static Sample {
    &STATE.samples[actor as usize - 1]
}
