//! One sound start: X4's start with a private word ('split') or the caller's ('observe'), its draws counted.
use x4::Ordering;
use x4::c::Word;
use x4::guard::{self, Flow};

use super::c_api::{self, Arguments, SoundFn};
use super::state::STATE;
use super::types::{DRAWS_UNKNOWN, MODE_SPLIT, SEED_DOMAIN};

/// The start: unarmed or without a word as it came; else on the private word, the caller's word back after it
/// (C: ss_run).
pub fn run(original: SoundFn, word: Option<Word<u64>>, call: Arguments) -> usize {
    STATE.calls.fetch_add(1, Ordering::SeqCst);
    let Some(word) = word.filter(|_| STATE.active.load(Ordering::SeqCst) != 0) else {
        return c_api::call_sound(original, call);
    };
    let main = x4::gate::on_frame_thread();
    let split = STATE.mode.get() == MODE_SPLIT;
    if !main {
        STATE.foreign.fetch_add(1, Ordering::SeqCst);
    }
    let saved = word.get();
    let mut seed = saved;
    if split {
        let counter = STATE.counter.fetch_add(1, Ordering::SeqCst) + 1;
        seed = c_api::lockstep_seed(SEED_DOMAIN, counter as u64);
        word.set(seed);
    }
    guard::finally_flow(
        || Flow::Done(c_api::call_sound(original, call)),
        |abnormal| {
            let exit = word.get();
            if split {
                word.set(saved);
            }
            let draws = c_api::actor_all_steps(seed, exit);
            if draws == DRAWS_UNKNOWN {
                STATE.unknown.fetch_add(1, Ordering::SeqCst);
            } else if draws != 0 {
                STATE.drew.fetch_add(1, Ordering::SeqCst);
                STATE.draws.fetch_add(i64::from(draws), Ordering::SeqCst);
            }
            if main {
                frame_count(draws);
            }
            if abnormal {
                STATE.failures.fetch_add(1, Ordering::SeqCst);
            }
        },
    )
}

/// The main thread's counts of the admitted step, restarted at a new one.
fn frame_count(draws: u32) {
    let tick = x4::gate::tick();
    if STATE.tick.get() != tick {
        STATE.tick.set(tick);
        STATE.frame_calls.set(0);
        STATE.frame_drew.set(0);
        STATE.frame_draws.set(0);
    }
    STATE.frame_calls.set(STATE.frame_calls.get().wrapping_add(1));
    if draws != 0 && draws != DRAWS_UNKNOWN {
        STATE.frame_drew.set(STATE.frame_drew.get().wrapping_add(1));
        STATE.frame_draws.set(STATE.frame_draws.get().wrapping_add(u64::from(draws)));
    }
}

/// The wrapper in the seven slots (X4 calls it, any thread): the test's start or X4's, on the thread's word
/// (C: ss_wrapper).
pub fn wrapper(call: Arguments) -> usize {
    let original = STATE.original_override.get().unwrap_or_else(c_api::start_own_sounds);
    run(original, c_api::thread_word(), call)
}
