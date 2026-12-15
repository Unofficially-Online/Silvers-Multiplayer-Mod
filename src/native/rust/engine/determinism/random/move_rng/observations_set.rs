//! Animations without a noted play: the first ask in a body's Move takes a note from X4's answers; a later ask
//! whose elapsed X4 moved forward sets the start again (C's bclk_observe).
use x4::c::Opaque;
use x4::{Ordering, gate};

use super::c_api;
use super::clock_compute::{now_read, x4_answer};
use super::notes_find::{entry_find, motion_key, note_find};
use super::state::STATE;
use super::types::{Entry, ask};

/// Observe X4's answers about `motion` for the body whose Move runs.
pub fn observation_set(object: Opaque, character: u64, motion: u64) {
    let clock = &STATE.clock;
    let mut now = 0.0;
    let npc = c_api::body_npc();
    if clock.observe_on.load(Ordering::SeqCst) == 0
        || clock.clock_on.load(Ordering::SeqCst) == 0
        || c_api::inside() == 0
        || npc == 0
        || !gate::on_frame_thread()
        || !now_read(&mut now)
    {
        return;
    }
    super::load_clock::first(now);
    let found = note_find(npc, motion_key(motion));
    if let Some(at) = found
        && clock.entries.at(at).observed == 0
    {
        // A noted play (running, spent or without a control yet): as before.
        return;
    }
    let elapsed = x4_answer(ask::ELAPSED, object, character, motion);
    if !(elapsed >= 0.0) || !elapsed.is_finite() {
        return;
    }
    if let Some(at) = found {
        let e = clock.entries.at(at);
        if e.whole > 0.0 {
            let spent = e.over_tick != 0 && gate::tick() > e.over_tick;
            if !spent && elapsed > e.seen {
                // Running, and X4 stepped it forward: exact.
                clock.entries.set_at(at, Entry { start: now - elapsed, seen: elapsed, ..e });
                clock.refined.fetch_add(1, Ordering::SeqCst);
            }
            // Spent: over until a play notes it.
            return;
        }
    }
    let remaining = x4_answer(ask::REMAINING, object, character, motion);
    if !(remaining > 0.0) || !remaining.is_finite() {
        return;
    }
    if gate::tick() == 0 && clock.load_mode.load(Ordering::SeqCst) == 2 {
        clock.load_boot.fetch_add(1, Ordering::SeqCst);
        return;
    }
    let mut start = now - elapsed;
    let mut whole = elapsed + remaining;
    let mut seen = elapsed;
    if let Some((base, duration)) = super::load_clock::note(npc, motion_key(motion), now, start, whole) {
        start = base;
        whole = duration;
        seen = f64::INFINITY;
    }
    let at = match found {
        Some(at) => at,
        None => entry_find(c_api::body_npc(), motion_key(motion), true).expect("made"),
    };
    let e = clock.entries.at(at);
    clock.entries.set_at(at, Entry { start, whole, seen, observed: 1, over_tick: 0, ..e });
    clock.observed.fetch_add(1, Ordering::SeqCst);
}
