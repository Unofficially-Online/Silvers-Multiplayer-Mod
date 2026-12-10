//! What X4 put into its block between two calls: the words' classes, the diff of two states, and the recorded
//! words put back into a state by class (C: osolv_class, osolv_lanes, osolv_diff, osolv_apply).
use x4::data::motion_solver::proposed as solver;
use x4::data::velocity_controller;
use x4::math::sqrt;

use super::types::{ALL, CHUNK, CLASS_CLOCK, CLASS_OTHER, CLASS_WANTED, DELTAS, Delta, SolverState, WORDS};

/// Word `index` of a state, the block's words followed by the acceleration's 4 (C's `s->words[index]` past the
/// block).
pub fn word_at(s: &SolverState, index: usize) -> u64 {
    if index < WORDS { s.words[index] } else { s.acceleration[index - WORDS] }
}

/// Set word `index` of a state, as word_at reads it (C's osolv_word).
pub fn set_word(s: &mut SolverState, index: usize, value: u64) {
    if index < WORDS {
        s.words[index] = value;
    } else {
        s.acceleration[index - WORDS] = value;
    }
}

/// The class of a block word: the clock's, a wanted velocity's, or another (C's osolv_class).
pub fn class_of(index: usize) -> u32 {
    if index == 1 || index == 2 || index == 3 || index == 8 {
        return CLASS_CLOCK; // +0x08 left over, +0x10 dt, +0x18 substeps, +0x40 time
    }
    for controller in [solver::LINEAR_CONTROLLER, solver::ANGULAR_CONTROLLER] {
        let at = (controller + velocity_controller::WANTED) / 8;
        let flag = (controller + velocity_controller::CHANGED) / 8;
        if (index >= at && index < at + 6) || index == flag {
            return CLASS_WANTED;
        }
    }
    CLASS_OTHER
}

/// The distance of the first three lanes of two float vectors, in doubles (C's osolv_lanes).
pub fn lanes(a: &[f32], b: &[f32]) -> f64 {
    let mut n = 0.0f64;
    for i in 0..3 {
        let d = f64::from(a[i]) - f64::from(b[i]);
        n += d * d;
    }
    sqrt(n)
}

/// `pre` against the state after the step before: the words X4 put in, and what it did to the pose and the
/// velocity (C's osolv_diff).
pub fn diff(d: &mut Delta, before: &SolverState, pre: &SolverState) {
    d.count = 0;
    d.overflow = 0;
    d.foreign = 0;
    d.foreign_p = 0.0;
    d.foreign_v = 0.0;
    d.foreign_w = 0.0;
    let mut at = 0;
    while at < ALL {
        let n = if ALL - at < CHUNK { ALL - at } else { CHUNK };
        if (at..at + n).all(|i| word_at(before, i) == word_at(pre, i)) {
            at += CHUNK;
            continue;
        }
        for i in at..at + n {
            if word_at(before, i) == word_at(pre, i) {
                continue;
            }
            if d.count as usize >= DELTAS {
                d.overflow += 1;
                continue;
            }
            d.index[d.count as usize] = i as u16;
            d.value[d.count as usize] = word_at(pre, i);
            d.count += 1;
        }
        at += CHUNK;
    }
    d.pose = pre.pose;
    d.velocity = pre.velocity;
    if bits(&before.pose) != bits(&pre.pose) {
        d.foreign |= 1;
        d.foreign_p = lanes(&before.pose, &pre.pose);
    }
    if bits(&before.velocity) != bits(&pre.velocity) {
        d.foreign |= 2;
        d.foreign_v = lanes(&before.velocity, &pre.velocity);
        d.foreign_w = lanes(&before.velocity[4..], &pre.velocity[4..]);
    }
}

/// The recorded words of `d` whose class is in `classes` (a bit per class) into `s` (C's osolv_apply).
pub fn put_words(s: &mut SolverState, d: &Delta, classes: u32) {
    for i in 0..d.count as usize {
        let index = usize::from(d.index[i]);
        if classes >> class_of(index) & 1 != 0 {
            set_word(s, index, d.value[i]);
        }
    }
}

/// The bit patterns of floats, as C's memcmp sees them.
pub fn bits<const N: usize>(values: &[f32; N]) -> [u32; N] {
    values.map(f32::to_bits)
}
