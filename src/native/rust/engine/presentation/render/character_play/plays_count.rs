//! Per-frame ordinals by asset pair (for rows) and by the pre-play random word (for seeds).
use super::c_api as c;
use super::state::bump;
use super::types::PAIRS;

/// Reset the working lengths only. Old slots are overwritten at first use in the new frame.
pub fn begin_frame() {
    if c::tick.get() != c::issued() {
        c::tick.set(c::issued());
        c::frame_calls.set(0);
        c::pair_count.set(0);
        c::caller_count.set(0);
    }
}

/// The overflow value uses the frame count at this particular point in the play.
fn overflow() -> u32 {
    0x8000_0000 | c::frame_calls.get() as u32
}

/// Reserve a pair ordinal before counting this play, charging overflow only for the pair table.
pub fn pair(character: u64, motion: u64) -> u32 {
    let count = c::pair_count.get();
    for i in 0..count {
        if c::pair_character(i) == character && c::pair_motion(i) == motion {
            return c::next_pair(i);
        }
    }
    if count == PAIRS {
        bump(&c::overflow);
        return overflow();
    }
    c::set_character(count, character);
    c::set_motion(count, motion);
    c::start_pair(count);
    c::pair_count.set(count + 1);
    0
}

/// Reserve a caller ordinal after counting this play. Local asset keys never enter the seed.
pub fn caller(word: u64) -> u32 {
    let count = c::caller_count.get();
    for i in 0..count {
        if c::caller_word(i) == word {
            return c::next_caller(i);
        }
    }
    if count == PAIRS {
        return overflow();
    }
    c::set_caller(count, word);
    c::start_caller(count);
    c::caller_count.set(count + 1);
    0
}
