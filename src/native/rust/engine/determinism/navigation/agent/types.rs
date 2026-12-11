//! The module's numbers, X4's function types and its one record (C's agent/types.h).
use x4::c::Opaque;
use x4::thunk::Slot;
use x4::{Address, Cell};

/// The thunk slot UpdateBatch's call is aimed at: a jump to the update wrapper (C's `thunk + 256`).
pub const UPDATE_SLOT: Slot = Slot::at(256);
/// The seed domain of a fixture ship's update ("AGENT_RN").
pub const DOMAIN: u64 = 0x4147_454e_545f_524e;
/// Fixture actor slots (the registry's ACTOR_CAPACITY; compared with C at start).
pub const ACTOR_SLOTS: usize = 30;
/// The u32 words of an Agent's limits a sample keeps before and after the update.
pub const LIMIT_WORDS: usize = 24;
/// The bytes of the call's rel32 the compare-and-swap writes.
pub const REL_BYTES: usize = 4;

/// X4's Agent update (C's agent_fn): the Agent, its commands, dt, the game time, the cheap flag.
pub type AgentFn = extern "C" fn(Opaque, Opaque, f32, f64, u8);
/// X4's flight-parameter refresh (C's params_fn): the controller, the destination, a flag.
pub type ParamsFn = extern "C" fn(Opaque, Opaque, u8);

/// A fixture ship's last Agent update (C's agent_sample): written by the pathing thread of that ship, read by
/// gate.agent on the UI thread.
#[repr(C)]
pub struct Sample {
    /// The ship's Agent (set by the registry and the snapshot fixture).
    pub agent: Cell<Address>,
    /// The tick of the last update.
    pub tick: Cell<u64>,
    /// Updates in that tick.
    pub calls: Cell<u64>,
    /// Of them, the ones X4 asked cheap.
    pub cheap: Cell<u64>,
    /// Of them, the ones run cheap (none with agent_full).
    pub applied_cheap: Cell<u64>,
    /// The thread's random word before X4's update.
    pub rng_before: Cell<u64>,
    /// The thread's random word after X4's update.
    pub rng_after: Cell<u64>,
    /// The update's game time (the double's bits).
    pub time: Cell<u64>,
    /// The thread's game time (the double's bits).
    pub tls_time: Cell<u64>,
    /// The update's dt (the float's bits).
    pub dt: Cell<u32>,
    /// The thread's view selector.
    pub tls_view: Cell<u32>,
    /// The Agent's limits before the update.
    pub limits_before: Cell<[u32; LIMIT_WORDS]>,
    /// The Agent's limits after the update.
    pub limits_after: Cell<[u32; LIMIT_WORDS]>,
}
x4::cell_struct!(Sample {
    agent,
    tick,
    calls,
    cheap,
    applied_cheap,
    rng_before,
    rng_after,
    time,
    tls_time,
    dt,
    tls_view,
    limits_before,
    limits_after
});

impl Sample {
    /// A sample before any update (C's zero-initialised array element).
    pub const fn zero() -> Self {
        Self {
            agent: Cell::new(Address::NULL),
            tick: Cell::new(0),
            calls: Cell::new(0),
            cheap: Cell::new(0),
            applied_cheap: Cell::new(0),
            rng_before: Cell::new(0),
            rng_after: Cell::new(0),
            time: Cell::new(0),
            tls_time: Cell::new(0),
            dt: Cell::new(0),
            tls_view: Cell::new(0),
            limits_before: Cell::new([0; LIMIT_WORDS]),
            limits_after: Cell::new([0; LIMIT_WORDS]),
        }
    }
}
