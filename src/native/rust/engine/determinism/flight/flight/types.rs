//! Flight's numbers, X4's function types and its records (C's flight/types.h).
use x4::c::Opaque;
use x4::thunk::Slot;
use x4::{Address, AtomicI64, Cell};

/// Fixture actor slots (the registry's ACTOR_CAPACITY; compared with C at start).
pub const ACTOR_SLOTS: usize = 30;
/// Obstacles a sample keeps per phase (C's FLIGHT_OBSTACLES).
pub const OBSTACLES: usize = 64;
/// The u32 words of one obstacle (X4's obstacle record is 0x80 bytes).
pub const OBSTACLE_WORDS: usize = 0x80 / 4;
/// Obstacles X4's list may hold before the read refuses it.
pub const OBSTACLES_MAX: usize = 65536;
/// The words of the slot the sample keeps before and after the update.
pub const SLOT_WORDS: usize = 24;
/// The words of the model's first bytes the sample keeps (X4's model is 0x3a0 bytes).
pub const MODEL_WORDS: usize = 0x3a0 / 4;
/// The words of the Agent's limits the sample keeps.
pub const LIMIT_WORDS: usize = 0x60 / 4;
/// The words of a pathing slot and of the Agent's parameters the sample keeps.
pub const BLOCK_WORDS: usize = 0x1a0 / 4;
/// The model's leading pointer bytes the sample clears (its vtable, agent and the like).
pub const MODEL_POINTERS: usize = 0x20;
/// The model's behaviour pointers (+0x70, +0x78) the sample clears.
pub const MODEL_BEHAVIOURS: usize = 0x70;
/// Their bytes.
pub const MODEL_BEHAVIOURS_SIZE: usize = 0x10;
/// The named fault sites (C's FLIGHT_FAULT_SITES).
pub const FAULT_SITES: usize = 6;
/// Rows a site may fill (C's FLIGHT_FAULT_ROWS_PER_SITE).
pub const FAULT_ROWS_PER_SITE: usize = 4;
/// Rows of the fault ring (C's FLIGHT_FAULT_RING).
pub const FAULT_RING: usize = FAULT_SITES * FAULT_ROWS_PER_SITE;
/// The seed domain of a fixture ship's update: the ASCII text "FLIGHTRN".
pub const DOMAIN: u64 = 0x464c_4947_4854_524e;
/// The seed domain of a fixture model's constructor angles: the ASCII text "STEERINI".
pub const INIT_DOMAIN: u64 = 0x5354_4545_5249_4e49;
/// The bytes of the constructor's head that become a jump.
pub const JUMP_LENGTH: usize = 5;
/// The jump's opcode (`jmp rel32`).
pub const JUMP_REL32: u8 = 0xe9;
/// The thunk slot the constructor's jump leads to: its copied head is X4's constructor, its dispatch our hook
/// (C's thunk + 640 and thunk + 672).
pub const CTOR_SLOT: Slot = Slot::at(640);
/// The obstacle probe's two banks of 18 vectors in the Agent (C's literal agent + 0x730).
pub const PROBE_BANKS: usize = 0x730;
/// Probe ranges in a PROBES row.
pub const PROBE_RANGES: usize = 18;
/// Words of one probe bank.
pub const PROBE_BANK_WORDS: usize = 72;

/// Fault site: a fixture's Agent no longer belongs to its ship at a construction.
pub const FAULT_STALE_AGENT: u32 = 0;
/// Fault site: a fixture's model no longer belongs to its ship at an update.
pub const FAULT_STALE_MODEL: u32 = 1;
/// Fault site: the obstacles before the update were unreadable.
pub const FAULT_AVOIDANCE_BEFORE: u32 = 2;
/// Fault site: the obstacles after the update were unreadable.
pub const FAULT_AVOIDANCE_AFTER: u32 = 3;
/// Fault site: a fixture's construction was not the model expected (fatal).
pub const FAULT_CONSTRUCT: u32 = 4;
/// Fault site: X4's update left by an exception (fatal when keyed).
pub const FAULT_UNWIND: u32 = 5;
/// The sites' names in the rows (C's flight_fault_names).
pub const FAULT_NAMES: [&str; FAULT_SITES] =
    ["stale_agent", "stale_model", "avoidance_before", "avoidance_after", "construct", "unwind"];

/// X4's Steering update (C's flight_fn): the model, the slot, dt, the game time, cheap, player.
pub type FlightFn = extern "C" fn(Opaque, Opaque, f32, f64, u8, u8);
/// X4's float draw (C's flight_random_fn): the word, the limit.
pub type RandomFn = extern "C" fn(*mut u64, f32) -> f32;
/// X4's Steering constructor (C's flight_ctor_fn): the model, its Agent; the model.
pub type CtorFn = extern "C" fn(Opaque, Opaque) -> Opaque;
/// The diagnostic's observer of every Steering update: the model, the slot, 0 before / 1 after, cheap.
pub type ObserverFn = extern "C" fn(Opaque, Opaque, u32, u8);

/// A fixture ship's steering record (C's flight_sample): the pathing thread of that ship writes it,
/// gate.flight and gate.avoidance read it on the UI thread, the registry and the constructor set its model
/// and Agent.
#[repr(C)]
pub struct Sample {
    /// The fixture's Steering model (NULL: not a fixture, or retired).
    pub model: Cell<Address>,
    /// Its Agent.
    pub agent: Cell<Address>,
    /// The tick of the calls counted.
    pub tick: Cell<u64>,
    /// Updates in that tick.
    pub calls: Cell<u64>,
    /// Of them, the ones X4 asked cheap.
    pub cheap: Cell<u64>,
    /// Of them, the ones run cheap (none with flight_full).
    pub applied_cheap: Cell<u64>,
    /// The thread's word as X4's update began (0 without a word).
    pub rng_before: Cell<u64>,
    /// The thread's word as X4's update returned.
    pub rng_after: Cell<u64>,
    /// dt, the float's bits.
    pub dt: Cell<u32>,
    /// The slot's first words before the update.
    pub before: Cell<[u32; SLOT_WORDS]>,
    /// The same after it.
    pub after: Cell<[u32; SLOT_WORDS]>,
    /// The model's bytes before the update, its pointers cleared.
    pub model_before: Cell<[u32; MODEL_WORDS]>,
    /// The Agent's limits before the update.
    pub agent_limits: Cell<[u32; LIMIT_WORDS]>,
    /// The slot before the update (local diagnostics, not portable).
    pub slot_before: Cell<[u32; BLOCK_WORDS]>,
    /// The Agent's parameters from its limits on (local diagnostics, not portable).
    pub params_before: Cell<[u32; BLOCK_WORDS]>,
    /// The obstacles' time before (0) and after (1), the double's bits.
    pub avoidance_time: Cell<[u64; 2]>,
    /// The obstacles kept before and after.
    pub avoidance_count: Cell<[u32; 2]>,
    /// The obstacles before and after.
    pub avoidance: Cell<[[[u32; OBSTACLE_WORDS]; OBSTACLES]; 2]>,
    /// The behaviour's vtable as a 9.00 RVA (0 without a behaviour).
    pub behaviour_rva: Cell<u64>,
    /// The model whose constructor angles were drawn (once per lifetime).
    pub initialized_model: Cell<Address>,
    /// Draws made for this fixture.
    pub init_generation: Cell<u64>,
    /// The call's time argument, its bits.
    pub time_bits: Cell<u64>,
    /// The thread's game time, its bits.
    pub tls_time: Cell<u64>,
    /// The thread's view selector.
    pub tls_view: Cell<u32>,
    /// The call's cheap argument.
    pub last_cheap: Cell<u8>,
    /// The call's player argument.
    pub last_player: Cell<u8>,
    /// The Steering counter at entry.
    pub seq_in: Cell<u64>,
    /// The Steering counter at the fixture's exit.
    pub seq_out: Cell<u64>,
    /// The slot's offset from the Agent.
    pub slot_rel: Cell<u64>,
    /// The thread that ran the update.
    pub thread: Cell<u32>,
    /// The pathing manager's read bank at entry (u32::MAX when unreadable).
    pub bank_read: Cell<u32>,
    /// Its write bank at entry.
    pub bank_write: Cell<u32>,
}
x4::cell_struct!(Sample {
    model,
    agent,
    tick,
    calls,
    cheap,
    applied_cheap,
    rng_before,
    rng_after,
    dt,
    before,
    after,
    model_before,
    agent_limits,
    slot_before,
    params_before,
    avoidance_time,
    avoidance_count,
    avoidance,
    behaviour_rva,
    initialized_model,
    init_generation,
    time_bits,
    tls_time,
    tls_view,
    last_cheap,
    last_player,
    seq_in,
    seq_out,
    slot_rel,
    thread,
    bank_read,
    bank_write
});

impl Sample {
    /// A sample before any update (C's zero-initialised array element).
    pub const fn zero() -> Self {
        Self {
            model: Cell::new(Address::NULL),
            agent: Cell::new(Address::NULL),
            tick: Cell::new(0),
            calls: Cell::new(0),
            cheap: Cell::new(0),
            applied_cheap: Cell::new(0),
            rng_before: Cell::new(0),
            rng_after: Cell::new(0),
            dt: Cell::new(0),
            before: Cell::new([0; SLOT_WORDS]),
            after: Cell::new([0; SLOT_WORDS]),
            model_before: Cell::new([0; MODEL_WORDS]),
            agent_limits: Cell::new([0; LIMIT_WORDS]),
            slot_before: Cell::new([0; BLOCK_WORDS]),
            params_before: Cell::new([0; BLOCK_WORDS]),
            avoidance_time: Cell::new([0; 2]),
            avoidance_count: Cell::new([0; 2]),
            avoidance: Cell::new([[[0; OBSTACLE_WORDS]; OBSTACLES]; 2]),
            behaviour_rva: Cell::new(0),
            initialized_model: Cell::new(Address::NULL),
            init_generation: Cell::new(0),
            time_bits: Cell::new(0),
            tls_time: Cell::new(0),
            tls_view: Cell::new(0),
            last_cheap: Cell::new(0),
            last_player: Cell::new(0),
            seq_in: Cell::new(0),
            seq_out: Cell::new(0),
            slot_rel: Cell::new(0),
            thread: Cell::new(0),
            bank_read: Cell::new(0),
            bank_write: Cell::new(0),
        }
    }
}

/// One named fault (C's flight_fault_row_t): `ready` is its index + 1 once the row is whole (interlocked), so
/// a reader on the UI thread never sees half a row.
#[repr(C)]
pub struct FaultRow {
    /// Index + 1 when written.
    pub ready: AtomicI64,
    /// The tick.
    pub tick: Cell<u64>,
    /// The runtime ID the fault found (0 when none).
    pub other: Cell<u64>,
    /// The site.
    pub site: Cell<u32>,
    /// The actor.
    pub actor: Cell<u32>,
    /// 1 when the fault stops the gate.
    pub fatal: Cell<u32>,
}
x4::cell_struct!(FaultRow { ready, tick, other, site, actor, fatal });

impl FaultRow {
    /// An empty row (C's zeroed static).
    pub const fn zero() -> Self {
        Self {
            ready: AtomicI64::new(0),
            tick: Cell::new(0),
            other: Cell::new(0),
            site: Cell::new(0),
            actor: Cell::new(0),
            fatal: Cell::new(0),
        }
    }
}
