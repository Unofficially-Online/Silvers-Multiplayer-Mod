//! The character class's three animation answers, through the swapped vtable entries: X4's answer first, then
//! the clock's for the body whose Move runs, and a row (C's bclk_active, bclk_remaining, bclk_elapsed).
use x4::c::Opaque;
use x4::{Ordering, gate};

use super::c_api::{self, ActiveAnswer, Answer};
use super::characters_set::character_set;
use super::clock_compute::clock_answer;
use super::observations_set::observation_set;
use super::plays_set::play_adopt;
use super::rows_log::clock_note_log;
use super::sites::ANSWER_SITES;
use super::state::STATE;
use super::types::ask;

/// An ask inside a body's Move: the character is that body's (C's bclk_asked).
pub fn ask_note(character: u64) {
    let npc = c_api::body_npc();
    if c_api::inside() != 0
        && npc != 0
        && gate::on_frame_thread()
        && STATE.clock.clock_on.load(Ordering::SeqCst) != 0
    {
        character_set(character, npc);
    }
}

/// What every answer does after X4's: note the ask, adopt a waiting play, observe, then the clock's answer.
fn clock_after(object: Opaque, character: u64, motion: u64) -> Option<(f64, f64)> {
    ask_note(character);
    play_adopt(character, motion);
    observation_set(object, character, motion);
    clock_answer(motion)
}

/// Is the animation still active (slot 26).
pub extern "C" fn active_answer(object: Opaque, character: u64, motion: u64, queued: u8) -> u8 {
    let x4: ActiveAnswer = ANSWER_SITES[0].target.as_c_fn();
    let mut answer = x4(object, character, motion, queued);
    if let Some((elapsed, whole)) = clock_after(object, character, motion) {
        answer = u8::from(elapsed < whole);
    }
    clock_note_log(ask::ACTIVE, motion, u64::from(answer));
    answer
}

/// The animation's remaining time (slot 27).
pub extern "C" fn remaining_answer(object: Opaque, character: u64, motion: u64) -> f64 {
    let x4: Answer = ANSWER_SITES[1].target.as_c_fn();
    let mut answer = x4(object, character, motion);
    if let Some((elapsed, whole)) = clock_after(object, character, motion) {
        answer = if whole > elapsed { whole - elapsed } else { 0.0 };
    }
    clock_note_log(ask::REMAINING, motion, answer.to_bits());
    answer
}

/// The animation's elapsed time (slot 28).
pub extern "C" fn elapsed_answer(object: Opaque, character: u64, motion: u64) -> f64 {
    let x4: Answer = ANSWER_SITES[2].target.as_c_fn();
    let mut answer = x4(object, character, motion);
    if let Some((elapsed, _)) = clock_after(object, character, motion) {
        answer = elapsed;
    }
    clock_note_log(ask::ELAPSED, motion, answer.to_bits());
    answer
}
