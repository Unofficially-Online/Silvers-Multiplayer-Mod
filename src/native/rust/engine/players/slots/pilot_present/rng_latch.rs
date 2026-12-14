//! The thread's simulation RNG word kept before a call of this client's own into X4 (pres_rng_hold).
use x4::c::Word;

use super::c_api;

/// The calling thread's simulation RNG word now (0 when the thread has none) and where it lives, for
/// rng_restore::restore after the call (C's `uint64_t word = 0, *rng = pres_rng_hold(&word)`).
pub fn latch() -> (u64, Option<Word<u64>>) {
    let rng = c_api::thread_rng_word();
    (rng.map_or(0, Word::get), rng)
}

/// pres_rng_hold for C callers: the word into `word`, its place answered.
pub fn latch_into(word: Word<u64>) -> Option<Word<u64>> {
    let (now, rng) = latch();
    word.set(now);
    rng
}
