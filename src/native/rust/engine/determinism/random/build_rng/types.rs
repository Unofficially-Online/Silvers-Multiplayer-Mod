//! Build RNG's constants (C: determinism/random/build_rng/types.h).

/// The draw's seed domain, the ASCII text "X4LBUILD" (C's BRNG_DOMAIN).
pub const DOMAIN: u64 = 0x5834_4c42_5549_4c44;
/// The admitted boot phase (C's `boot_phase == 3`).
pub const PHASE_ADMITTED: i32 = 3;
/// World identity's class "no portable key" (C's WORLD_KEY_NONE).
pub const KEY_NONE: u32 = 2;
/// brng_state's answer: the site calls X4's draw.
pub const SITE_ORIGINAL: i32 = 0;
/// brng_state's answer: the site calls our page.
pub const SITE_OURS: i32 = 1;
