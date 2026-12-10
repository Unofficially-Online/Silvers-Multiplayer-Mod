//! Time: the performance counter in microseconds, and X4's clock of a solver block, which counts a step's
//! substeps before every call (C: osolv_now_us, osolv_clock).
// C's NaN-refusing tests kept as written.
#![allow(clippy::nonminimal_bool, clippy::manual_range_contains)]
use x4::data::motion_solver::proposed as solver;
use x4::float::to_i32_c;
use x4::math::{floor, isfinite};

use super::types::SolverState;

/// The word of the substep length.
pub const STEP_WORD: usize = solver::SUBSTEP_LENGTH / 8;
/// The word of the time left over from the step before.
pub const LEFT_WORD: usize = solver::REMAINDER / 8;
/// The word of this step's time.
pub const DT_WORD: usize = solver::STEP_DT / 8;
/// The word whose low half is the substep count.
pub const SUBSTEPS_WORD: usize = solver::SUBSTEPS / 8;
/// The word of the block's clock.
pub const TIME_WORD: usize = solver::CLOCK / 8;
/// The word of the time the block has flown to.
pub const DONE_WORD: usize = solver::TIME_DONE / 8;

/// The performance counter in microseconds (C's osolv_now_us: 1e6 * count / frequency, in doubles).
pub fn now_us() -> f64 {
    let count = x4::os::performance_counter();
    let frequency = x4::os::performance_frequency();
    1e6 * count as f64 / frequency as f64
}

/// A block word as a double.
pub fn f64_word(s: &SolverState, index: usize) -> f64 {
    f64::from_bits(s.words[index])
}

/// X4's clock of the block (0xd94700): the time left over and this step's, in whole substeps. False: not a block
/// X4 leaves (C's osolv_clock).
pub fn clock(s: &mut SolverState) -> bool {
    let step = f64_word(s, STEP_WORD);
    let mut left = f64_word(s, LEFT_WORD);
    let dt = f64_word(s, DT_WORD);
    let mut time = f64_word(s, TIME_WORD);
    if !(step > 1e-4 && step < 1.0)
        || !(dt > 1e-4 && dt < 1.0)
        || !(left >= -1.0 && left <= 1.0)
        || !isfinite(time)
    {
        return false;
    }
    let x = dt + left;
    let n = floor(x / step);
    let substeps = to_i32_c(n);
    left = x - n * step;
    time += dt;
    s.words[LEFT_WORD] = left.to_bits();
    // C's 4-byte store at +0x18: the low half of the word (little-endian), the high half kept.
    s.words[SUBSTEPS_WORD] = (s.words[SUBSTEPS_WORD] & !u64::from(u32::MAX)) | u64::from(substeps as u32);
    s.words[TIME_WORD] = time.to_bits();
    true
}
