//! The thread's word around one hooked call: set to the call's word on entry, the caller's back on leaving.
use x4::c::Word;
use x4::{Ordering, gate};

use super::c_api::{lockstep_seed, rng_steps, thread_word};
use super::state::STATE;
use super::types::{DOMAIN, UNKNOWN_STEPS};

/// On the simulation thread in an admitted frame, armed (C's prng_live).
pub fn live_verify() -> bool {
    STATE.installed.get() != 0 && gate::active() && gate::boot_phase() == 3 && gate::on_frame_thread()
}

/// The combat check's private word: the counter's next value mixed; music, this client's own (C's
/// prng_private).
fn private_compute() -> u64 {
    let counter = STATE.counter.get().wrapping_add(1);
    STATE.counter.set(counter);
    lockstep_seed(DOMAIN, counter, 0, 0, 0, 0)
}

/// Set the thread's word to `seed` for entry `which`, keeping the caller's in `saved`; None (no swap) when not
/// live (a call off the simulation thread counted) or the thread has no word (C's prng_enter_with).
pub fn word_enter_with(which: usize, seed: u64, saved: &mut u64) -> Option<Word<u64>> {
    if !live_verify() {
        if !gate::on_frame_thread() {
            STATE.foreign.fetch_add(1, Ordering::SeqCst);
        }
        return None;
    }
    let word = thread_word()?;
    STATE.calls.set_at(which, STATE.calls.at(which).wrapping_add(1));
    *saved = word.get();
    word.set(seed);
    Some(word)
}

/// As word_enter_with with the private word, which `seed` receives (C's prng_enter).
pub fn word_enter(which: usize, saved: &mut u64, seed: &mut u64) -> Option<Word<u64>> {
    if !live_verify() {
        return word_enter_with(which, 0, saved);
    }
    *seed = private_compute();
    word_enter_with(which, *seed, saved)
}

/// Put the caller's word back and count what the call drew from `seed` (C's prng_leave).
pub fn word_leave(which: usize, word: Word<u64>, saved: u64, seed: u64) {
    let exit = word.get();
    word.set(saved);
    if exit != seed {
        STATE.drew.set_at(which, STATE.drew.at(which).wrapping_add(1));
        let steps = rng_steps(seed, exit);
        if steps != UNKNOWN_STEPS {
            STATE.draws.set_at(which, STATE.draws.at(which).wrapping_add(u64::from(steps)));
        }
    }
}
