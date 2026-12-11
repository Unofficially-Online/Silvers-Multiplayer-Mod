//! sound_rng (C's rc_sound_word, rc_sound_float, rc_sound_choice): both draws of a sound start on a random word of
//! their own, so a sound never moves the thread's simulation word. The FloatState draw (stub 39) runs on a local
//! word; the choice (stub 40) runs X4's function with the thread's word swapped for one of ours and restored after,
//! also when an exception unwinds through it (C's __try / __finally). X4's sound threads.
use x4::lockstep::mix;
use x4::{Address, Ordering};

use super::super::c_api::{call_float_state, stub_count};
use super::super::state::{RandFn, STATE, SoundChoiceFn};
use super::super::types::SOUND_CALL;
use x4::c::Opaque;

/// The sound words' domain, "SOUND_RG".
const SOUND_DOMAIN: u64 = 0x534f_554e_445f_5247;

/// The next sound word: the domain mixed with the count of words handed out.
fn sound_word() -> u64 {
    let seeds = STATE.sound_seeds.fetch_add(1, Ordering::SeqCst).wrapping_add(1);
    mix(SOUND_DOMAIN ^ seeds.cast_unsigned())
}

/// A sound's FloatState draw (stub 39) on a word of its own; X4's state argument is not used.
pub fn sound_float(range: f32) -> f32 {
    stub_count(SOUND_CALL);
    let mut word = sound_word();
    let native: RandFn = STATE.sound_float_native.get().unwrap_or_else(|| {
        x4::image::address(x4::data::random::function::FLOAT_RANGE.rva).as_c_fn().expect("Random::FloatState")
    });
    call_float_state(native, &mut word, range)
}

/// A sound's choice (stub 40): X4's function with this thread's random word set to a sound word, restored after.
pub fn sound_choice(a: Opaque, b: Opaque, c: Opaque, d: Opaque) -> u64 {
    stub_count(SOUND_CALL + 1);
    let native: SoundChoiceFn = STATE.sound_choice_native.get().unwrap_or_else(|| {
        x4::image::address(x4::data::random::proposed::function::I32.rva)
            .as_c_fn()
            .expect("x4_random_i32 0x14f2550")
    });
    let word_at: Address = x4::tls::random_word_address();
    if word_at.is_null() {
        return native(a, b, c, d);
    }
    let saved = word_at.load_plain::<u64>();
    x4::guard::finally(
        || {
            word_at.store_plain(sound_word());
            native(a, b, c, d)
        },
        || word_at.store_plain(saved),
    )
}
