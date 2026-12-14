//! Records used by the AI observer and by C tests of dispatch provenance and RNG cleanup.
use x4::c::Opaque;
use x4::{Address, Cell};

/// The gate's ACTOR_CAPACITY.
pub const ACTORS: usize = 30;
/// Space for a script name, including the NUL.
pub const NAME_BYTES: usize = 96;
/// The interpreter's call signature.
pub type Run = extern "C" fn(Opaque);

/// Last observed script and per-tick run count for one fixture (ai_sample).
#[repr(C)]
pub struct Sample {
    /// Tick in which the last call started.
    pub tick: Cell<u64>,
    /// Calls made in this tick, including any active call.
    pub calls: Cell<u64>,
    /// FNV-1a of the name used to seed this run.
    pub script_hash: Cell<u64>,
    /// Program counter on entry.
    pub pc_before: Cell<u64>,
    /// Program counter on normal return.
    pub pc_after: Cell<u64>,
    /// RNG word as the interpreter sees it.
    pub rng_before: Cell<u64>,
    /// RNG word on return, before restoring the outer stream.
    pub rng_after: Cell<u64>,
    /// Latest name including the terminator. Later bytes keep their old values.
    pub script: Cell<[u8; NAME_BYTES]>,
}

impl Sample {
    /// A fixture that has not run a script yet.
    pub const fn new() -> Self {
        Self {
            tick: Cell::new(0),
            calls: Cell::new(0),
            script_hash: Cell::new(0),
            pc_before: Cell::new(0),
            pc_after: Cell::new(0),
            rng_before: Cell::new(0),
            rng_after: Cell::new(0),
            script: Cell::new([0; NAME_BYTES]),
        }
    }
}

/// One caller's verified identity, linked through the calling thread's ai_origin_current.
#[repr(C)]
pub struct Frame {
    /// Enclosing frame, if any.
    pub previous: Cell<Address>,
    /// Interpreter state supplied at the call site.
    pub exec: Cell<Opaque>,
    /// Tagged context's data pointer.
    pub value: Cell<usize>,
    /// Identity read from the context.
    pub id: Cell<u64>,
    /// The caller, installed word and both identity reads all matched.
    pub valid: Cell<u32>,
    /// C clears the entire record.
    pub padding: Cell<u32>,
}

impl Frame {
    /// An unlinked frame with no verified identity.
    pub fn empty() -> Self {
        Self {
            previous: Cell::new(Address::NULL),
            exec: Cell::new(Opaque::NULL),
            value: Cell::new(0),
            id: Cell::new(0),
            valid: Cell::new(0),
            padding: Cell::new(0),
        }
    }
}

/// A single opportunity for the interpreter to consume the verified caller.
#[repr(C)]
pub struct Dispatch {
    /// Previous active dispatch on this thread.
    pub previous: Address,
    /// The frame which entered the interpreter.
    pub owner: Address,
    /// Set by the NPC observer once on a match.
    pub consumed: Cell<u32>,
    /// Tail alignment of ai_origin_dispatch.
    pub padding: u32,
}

/// Stack storage filled by the registry's entry, leave and abort functions.
#[repr(C, align(8))]
pub struct OriginScope(pub Cell<[u8; 296]>);
