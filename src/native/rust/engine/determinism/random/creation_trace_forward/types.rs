//! The nine hooked calls' kinds, their thunk slots and X4's originals as C function types (C:
//! diagnostics/traces/creation_trace_contract.h, which both builds share).
use x4::c::c_uint;

/// The trace kinds of the nine calls (C's enum creation_kind; compared with C at start).
pub mod kind {
    /// ShipGenerator::Generate.
    pub const GENERATE: u32 = 1;
    /// InitializeShip.
    pub const INITIALIZE: u32 = 2;
    /// The pilot creation.
    pub const PILOT: u32 = 3;
    /// The NavigationController create.
    pub const NAVIGATION: u32 = 4;
    /// The Agent constructor.
    pub const AGENT: u32 = 5;
    /// The movement-controller setter.
    pub const SETTER: u32 = 6;
    /// Random::FloatState.
    pub const RANDOM: u32 = 7;
    /// The SendEventImmediate call in the controller create.
    pub const EVENT_QUERY: u32 = 8;
    /// The PostEvent call in the controller create.
    pub const POST: u32 = 9;
}

/// How a closed record holds the call's answer (C's creation_leave result kind).
pub mod answer {
    /// No answer (a void call).
    pub const NONE: u32 = 0;
    /// A pointer or integer.
    pub const WORD: u32 = 1;
    /// A float's bits.
    pub const FLOAT: u32 = 2;
    /// A byte.
    pub const BYTE: u32 = 3;
}

/// The first thunk slot of the creation calls (C's CREATION_THUNK_FIRST): Generate's.
pub const THUNK_FIRST: u32 = 3072;
/// The bytes of one creation slot in the thunk page: InitializeShip's is THUNK_FIRST + 64, and so on.
pub const THUNK_STRIDE: u32 = 64;
/// The thunk slot that runs X4's original of the call of `kind` (GENERATE .. RANDOM; the event calls have
/// none).
pub const fn thunk_slot(kind: u32) -> u32 {
    THUNK_FIRST + (kind - kind::GENERATE) * THUNK_STRIDE
}

/// The frames the Generate hook walks for its spawn chain (C's `void *frames[16]`).
pub const CHAIN_FRAMES: usize = 16;
/// The image frames above the call site kept in the spawn scope (C's spawn.chain[4]).
pub const CHAIN_KEPT: u32 = 4;
/// Words of our room for C's spawn_rng_scope (C's 96 bytes; the record is the neighbour's, its layout unknown
/// here).
pub const SPAWN_SCOPE_WORDS: usize = 32;

/// X4's ShipGenerator::Generate (C's creation_generate_fn): ten arguments, the ship's handle.
pub type GenerateFn = extern "C" fn(usize, usize, usize, usize, u8, usize, usize, c_uint, u8, u8) -> usize;
/// X4's InitializeShip (C's creation_initialize_fn).
pub type InitializeFn = extern "C" fn(usize, usize, usize, usize, usize, u8, usize, c_uint, u8);
/// X4's pilot creation (C's creation_pilot_fn).
pub type PilotFn = extern "C" fn(usize, usize, usize, usize, usize, usize, usize) -> usize;
/// X4's NavigationController create (C's creation_navigation_fn; the fourth argument is never read).
pub type NavigationFn = extern "C" fn(usize, usize, usize, usize, u8, u8);
/// X4's Agent constructor (C's creation_agent_fn).
pub type AgentFn = extern "C" fn(usize, usize, usize, usize) -> usize;
/// X4's movement-controller setter (C's creation_setter_fn).
pub type SetterFn = extern "C" fn(usize, usize, u8);
/// X4's Random::FloatState (C's creation_random_fn): the generator state and a bound.
pub type RandomFn = extern "C" fn(*mut u64, f32) -> f32;
/// X4's SendEventImmediate query (C's creation_event_query_fn): owner, type, minimum, maximum, flag.
pub type EventQueryFn = extern "C" fn(usize, c_uint, f64, f64, u8) -> u8;
/// X4's PostEvent (C's creation_post_fn): owner, event, due time, flag.
pub type PostFn = extern "C" fn(usize, usize, f64, u8);
