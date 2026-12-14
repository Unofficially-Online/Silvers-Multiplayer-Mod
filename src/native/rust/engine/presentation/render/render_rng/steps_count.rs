//! X4's random-word generator step, and how many steps lie between two words (C's render_rng_step,
//! render_rng_distance).
use x4::data::random::proposed as pcg;

use super::types::{STEP_BOUND, UNKNOWN_STEPS};

/// One step of X4's generator (Random::FloatRange's state step; tools/dev/rng_steps.c): multiply, add, rotate right.
pub fn step(v: u64) -> u64 {
    v.wrapping_mul(pcg::PCG_MULTIPLIER).wrapping_add(pcg::PCG_INCREMENT).rotate_right(pcg::STEP_ROTATE_BITS)
}

/// Generator steps from `from` to `to`; UNKNOWN_STEPS when not reached within STEP_BOUND.
pub fn distance(mut from: u64, to: u64) -> u64 {
    for n in 0..=u64::from(STEP_BOUND) {
        if from == to {
            return n;
        }
        from = step(from);
    }
    UNKNOWN_STEPS
}
