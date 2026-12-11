//! The keyed seed of every ship's wreck drift (C's death_all_seed): the tick, the ship's portable key and the
//! kill reason, each mixed in alone (integer only; the Linux gate keys the same way).
use x4::lockstep;

use super::types::ALL_DOMAIN;

/// The word a keyed kill of the ship with portable key `key` runs on, in tick `tick` for reason `reason`.
pub fn all_seed(tick: u64, key: u64, reason: u32) -> u64 {
    lockstep::mix(lockstep::mix(lockstep::mix(ALL_DOMAIN ^ tick) ^ key) ^ u64::from(reason))
}
