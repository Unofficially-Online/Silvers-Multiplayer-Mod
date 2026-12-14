//! How many steps of X4's random-word generator lie between two words (other modules count with it too).
use x4::data::random::proposed as pcg;

use super::types::{STEP_CAP, UNKNOWN_DRAWS};

/// Generator steps from `from` to `to`; UNKNOWN_DRAWS when not reached within the cap.
pub fn steps_count(mut from: u64, to: u64) -> u32 {
    for n in 0..=STEP_CAP {
        if from == to {
            return n;
        }
        from = from.wrapping_mul(pcg::PCG_MULTIPLIER).wrapping_add(pcg::PCG_INCREMENT);
        from = from.rotate_right(pcg::STEP_ROTATE_BITS);
    }
    UNKNOWN_DRAWS
}
