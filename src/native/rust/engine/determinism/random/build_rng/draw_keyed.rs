//! The keyed draw (C's brng_run and brng_draw): the scheduler's draw seeded by the storage's portable key and the
//! game time that sits before the thread's word; the thread's word is neither read for the draw nor advanced.
use x4::c::Word;
use x4::data::{component, random, thread_state};
use x4::{Address, gate, lockstep};

use super::c_api::{self, DrawFn};
use super::state::{STATE, bump};
use super::types::{DOMAIN, KEY_NONE, PHASE_ADMITTED};

/// The game time's bits, read just before the thread's word; None when unreadable.
fn game_time(word: Word<u64>) -> Option<u64> {
    c_api::word_address(word)
        .offset(thread_state::GAME_TIME.wrapping_sub(thread_state::RNG_STATE))
        .read::<u64>()
}

/// The storage's portable key and its class; 0 and KEY_NONE without one.
fn storage_key(storage: Address) -> (u64, u32) {
    let mut klass = KEY_NONE;
    let mut key = 0;
    if !storage.is_null()
        && let Some(runtime) = storage.offset(component::RUNTIME_ID.offset).read::<u64>()
        && runtime != 0
    {
        key = c_api::world_identity_key(runtime, &mut klass);
    }
    (key, klass)
}

/// The storage's class (its vtable's 9.00 RVA) when the vtable lies in the image.
fn storage_class(storage: Address) -> Option<u64> {
    if storage.is_null() {
        return None;
    }
    storage.read::<u64>().and_then(c_api::image_rva)
}

/// One draw of `range` for `storage` with `draw` (testable with any draw function).
pub fn run(draw: DrawFn, word: Option<Word<u64>>, range: f32, storage: Address) -> f32 {
    let Some(now) = word.and_then(game_time) else {
        bump(&STATE.unmapped);
        return c_api::draw_word(draw, word, range);
    };
    let (key, klass) = storage_key(storage);
    if !(gate::active() && gate::boot_phase() == PHASE_ADMITTED) {
        bump(&STATE.loading);
    }
    if key == 0 {
        if let Some(class) = storage_class(storage) {
            let mut state = lockstep::seed(DOMAIN, 0, 0, class, now, u64::from(KEY_NONE));
            bump(&STATE.fallback);
            return draw(&mut state, range);
        }
        bump(&STATE.unmapped);
        return c_api::draw_word(draw, word, range);
    }
    let mut state = lockstep::seed(DOMAIN, 0, key, now, 0, u64::from(klass));
    bump(&STATE.keyed);
    draw(&mut state, range)
}

/// The trampoline's target: X4's Random::FloatRange, keyed.
pub fn draw(word: Option<Word<u64>>, range: f32, storage: Address) -> f32 {
    run(random::function::FLOAT_RANGE.as_c_fn(), word, range, storage)
}
