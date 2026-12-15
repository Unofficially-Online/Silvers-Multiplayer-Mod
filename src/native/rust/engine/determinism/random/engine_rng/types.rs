//! Engine RNG's constants (C: determinism/random/engine_rng/types.h).

/// The draw's seed domain, the ASCII text "ENGREFRN" (C's ERNG_DOMAIN).
pub const DOMAIN: u64 = 0x454e_4752_4546_524e;
/// The snapshot load's stream (C's ERNG_LOAD_STREAM); an admitted frame's is 0.
pub const LOAD_STREAM: u64 = 2;
/// Before the load, use tick zero and the controller attach stream.
pub const ATTACH_STREAM: u64 = 4;
/// The loading boot phase (C's `boot_phase == 2`).
pub const PHASE_LOADING: i32 = 2;
/// The admitted boot phase (C's `boot_phase == 3`).
pub const PHASE_ADMITTED: i32 = 3;
/// World identity's class "no portable key" (C's WORLD_KEY_NONE).
pub const KEY_NONE: u32 = 2;
/// erng_state's answer: the site calls X4's draw.
pub const SITE_ORIGINAL: i32 = 0;
/// erng_state's answer: the site calls our page.
pub const SITE_OURS: i32 = 1;
