//! The render RNG's modes, the session domain of its private word and the generator's search bound.
use core::ffi::c_int;

x4::c_enum!(
    /// native_gate_render_rng_split's mode (C's RENDER_RNG_OFF, RENDER_RNG_SPLIT, RENDER_RNG_OBSERVE).
    pub Mode: c_int { OFF = 0, SPLIT = 1, OBSERVE = 2 }
);

/// The session domain of the private word's seed, the ASCII text "X4LRENDR" (C's RENDER_RNG_DOMAIN).
pub const DOMAIN: u64 = u64::from_be_bytes(*b"X4LRENDR");
/// Generator steps searched before a word counts as unknown (C's RENDER_RNG_STEP_BOUND).
pub const STEP_BOUND: u32 = 65536;
/// `distance`'s answer when the word was not reached (C's UINT64_MAX).
pub const UNKNOWN_STEPS: u64 = u64::MAX;
/// The Lua status method's buffer (`char out[640]`).
pub const STATUS_BYTES: usize = 640;
