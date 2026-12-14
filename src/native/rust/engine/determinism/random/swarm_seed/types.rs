//! Swarm seed's constants (C: determinism/random/swarm_seed/types.h).
use x4::data::randomized_formation_shape::proposed::{pin, site};

/// The bytes of the pinned function (C's SWSEED_FN_SIZE).
pub const FUNCTION_BYTES: usize = pin::MEMBER_OFFSET_WHOLE.size as usize;
/// The site's offset inside the function (C's SWSEED_SITE - SWSEED_FN).
pub const SITE_IN_FUNCTION: usize = (site::SEED_IMUL_E9D689.rva - pin::MEMBER_OFFSET_WHOLE.rva) as usize;
/// X4's byte at the site: REX.WR, `imul r9, rcx` (x86 encoding).
pub const ORIGINAL: u8 = 0x4c;
/// Our byte: REX.WRB, `imul r9, r9` (x86 encoding).
pub const PATCHED: u8 = 0x4d;
