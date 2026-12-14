//! Keys, streams and generator steps (C's md/script_rng/keys.h and determinism/random/rng_steps.h).
use x4::data::random;
use x4::lockstep::{mix, seed};

use super::types::{DOMAIN, STEP_LIMIT};

/// A keyed scope's word: the lockstep seed of (domain + source, tick, owner, stream, ordinal, detail).
pub fn key(source: u32, tick: u64, owner: u64, stream: u64, ordinal: u64, detail: u64) -> u64 {
    seed(DOMAIN + u64::from(source), tick, owner, stream, ordinal, detail)
}

/// The stream of a script's entries of one source, kind and program length.
pub fn stream(script: u64, source: u32, kind: u32, program: u64) -> u64 {
    mix(script ^ mix((u64::from(source) << 56) ^ (u64::from(kind) << 48) ^ program))
}

/// Steps of X4's thread generator from `from` to `to`; u32::MAX after STEP_LIMIT steps.
pub fn steps(from: u64, to: u64) -> u32 {
    let mut word = from;
    let mut n = 0u32;
    while n <= STEP_LIMIT {
        if word == to {
            return n;
        }
        word =
            word.wrapping_mul(random::proposed::PCG_MULTIPLIER).wrapping_add(random::proposed::PCG_INCREMENT);
        word = word.rotate_right(random::proposed::STEP_ROTATE_BITS);
        n += 1;
    }
    u32::MAX
}
