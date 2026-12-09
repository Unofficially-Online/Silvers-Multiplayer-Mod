//! The simulation's answer for the body whose Move runs, from the thread's game time and the body's note (C's
//! bclk_now, bclk_x4, bclk_clock).
use x4::c::Opaque;
use x4::data::thread_state;
use x4::{Ordering, gate, tls};

use super::c_api::{self, Answer};
use super::notes_find::{motion_key, note_find};
use super::sites::ANSWER_SITES;
use super::state::STATE;
use super::types::Entry;

/// The thread's game time (beside its RNG word) into `now`, or the test's; false without an X4 block or when the
/// time is not finite (then `now` holds it anyway, as C's memcpy left it: an outside play keeps that value).
pub fn now_read(now: &mut f64) -> bool {
    if let Some(test_now) = STATE.clock.now_override.get() {
        *now = test_now();
        return true;
    }
    let Some(time) = tls::block_load::<f64>(thread_state::GAME_TIME) else {
        return false;
    };
    *now = time;
    time.is_finite()
}

/// X4's own remaining (`ask::REMAINING`) or elapsed (`ask::ELAPSED`) answer, or the test's.
pub fn x4_answer(which: u32, object: Opaque, character: u64, motion: u64) -> f64 {
    if let Some(answer) = STATE.clock.x4_override.get() {
        return answer(which, object, character, motion);
    }
    let x4: Answer = ANSWER_SITES[which as usize].target.as_c_fn();
    x4(object, character, motion)
}

/// A note spent by the clock: over from the tick after the one it was found over in.
fn spent(e: &Entry) -> bool {
    e.over_tick != 0 && gate::tick() > e.over_tick
}

/// The simulation's (elapsed, whole) for the body whose Move runs; None: X4's own answers (C's bclk_clock).
pub fn clock_answer(motion: u64) -> Option<(f64, f64)> {
    let clock = &STATE.clock;
    let npc = c_api::body_npc();
    if clock.clock_on.load(Ordering::SeqCst) == 0
        || c_api::inside() == 0
        || npc == 0
        || !gate::on_frame_thread()
    {
        return None;
    }
    let found = note_find(npc, motion_key(motion));
    let note = found.map(|at| clock.entries.at(at));
    if let Some(e) = note
        && e.observed != 0
        && e.whole > 0.0
        && spent(&e)
    {
        // An observed note spent: over.
        clock.answers.fetch_add(1, Ordering::SeqCst);
        return Some((e.whole, e.whole));
    }
    let (Some(at), Some(e)) = (found, note) else {
        return None;
    };
    if !(e.whole > 0.0) || spent(&e) {
        return None;
    }
    let mut now = 0.0;
    if !now_read(&mut now) {
        return None;
    }
    let elapsed = if now > e.start { now - e.start } else { 0.0 };
    if elapsed >= e.whole && e.over_tick == 0 {
        let over_tick = if gate::tick() != 0 { gate::tick() } else { 1 };
        clock.entries.set_at(at, Entry { over_tick, ..e });
    }
    clock.answers.fetch_add(1, Ordering::SeqCst);
    Some((elapsed, e.whole))
}
