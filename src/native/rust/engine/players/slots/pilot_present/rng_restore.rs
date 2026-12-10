//! The thread's simulation RNG word put back after a call of this client's own into X4 (pres_rng_back): this
//! client's own calls must not move the thread's simulation stream.
use core::sync::atomic::Ordering::SeqCst;

use x4::c::Word;

use super::state::STATE;

/// Puts `word` back into the thread's RNG word when the call moved it, and counts that.
pub fn restore(rng: Option<Word<u64>>, word: u64) {
    if let Some(rng) = rng
        && rng.get() != word
    {
        STATE.counts.rng_moved.fetch_add(1, SeqCst);
        rng.set(word);
    }
}
