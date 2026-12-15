//! The generator signature, slot and stack walk limits.
use x4::c::c_uint;

/// The first thunk slot of the creation calls (C's CREATION_THUNK_FIRST): Generate's.
pub const THUNK_FIRST: u32 = 3072;

/// The frames the Generate hook walks for its spawn chain (C's `void *frames[16]`).
pub const CHAIN_FRAMES: usize = 16;
/// The image frames above the call site kept in the spawn scope (C's spawn.chain[4]).
pub const CHAIN_KEPT: u32 = 4;
/// Words of our room for C's spawn_rng_scope (C's 96 bytes; the record is the neighbour's, its layout unknown
/// here).
pub const SPAWN_SCOPE_WORDS: usize = 32;

/// X4's ShipGenerator::Generate (C's creation_generate_fn): ten arguments, the ship's handle.
pub type GenerateFn = extern "C" fn(usize, usize, usize, usize, u8, usize, usize, c_uint, u8, u8) -> usize;
