//! The audio length store observed (an experiment, in no session): one row when the audio thread stores a traced
//! line's real sound length, the proof the deadline experiment routes on the length the audio reported. The stub
//! (kept C) does X4's store itself after this returns.
use x4::c::Opaque;
use x4::data::entity_speak_data;
use x4::{Ordering, os};

use super::c_api;
use super::speak_data_read::{clock_read, entity_read, speak_state_read};
use super::speakers_find::speaker_find;
use super::state::STATE;
use super::types::{READY_LIMIT, ReadySample, SpeakState};

/// The length `actual` stored for the line of `object` (C's npc_ready_observe). Inlined into the stub's export: a
/// debug build would make that a bare jump here, with no unwind entry beginning at the call's target as C's has.
#[inline(always)]
pub fn ready_observe(object: Opaque, actual: f64) {
    if c_api::stats_active() == 0 || c_api::boot_phase() != 3 {
        return;
    }
    let ready = &STATE.ready;
    ready.seen.fetch_add(1, Ordering::SeqCst);
    if os::thread_id() != c_api::ui_thread() {
        ready.foreign_thread.fetch_add(1, Ordering::SeqCst);
        return;
    }
    let entity = match entity_read(object) {
        Some(entity) if entity != 0 => entity,
        _ => {
            c_api::interrupt_failure();
            return;
        }
    };
    let owned = speaker_find(object, entity, false).filter(|&i| STATE.speakers[i].active_enqueue.get() != 0);
    let Some(i) = owned else {
        ready.foreign.set(ready.foreign.get().wrapping_add(1));
        return;
    };
    let saved = c_api::world_identity_lookup(entity);
    let mut state = SpeakState::ZERO;
    let Some(clock) = store_check(object, actual, i, saved, &mut state) else {
        c_api::interrupt_failure();
        return;
    };
    let speaker = &STATE.speakers[i];
    let bits = actual.to_bits();
    let count = ready.count.get() as usize;
    ready.count.set(count as u32 + 1);
    let ordinal = ready.calls.get().wrapping_add(1);
    ready.calls.set(ordinal);
    let repeat = speaker.ready_count.get().wrapping_add(1);
    speaker.ready_count.set(repeat);
    let mut s = ReadySample::ZERO;
    s.tick = c_api::stats_issued();
    s.ordinal = ordinal;
    s.enqueue = speaker.active_enqueue.get();
    s.origin = speaker.active_origin.get();
    s.saved = saved;
    s.start_event = speaker.active_start_event.get();
    s.generation = speaker.active_serial.get();
    s.page = state.page;
    s.line = state.line;
    s.duration = bits;
    s.estimate = state.duration;
    s.start = state.start;
    s.clock = clock;
    s.repeat = repeat;
    ready.samples.set_at(count, s);
    speaker.ready_serial.set(speaker.active_serial.get());
    speaker.ready_start_event.set(speaker.active_start_event.get());
    speaker.ready_duration.set(bits);
}

// C's order, each read only when the checks before it passed: an active line of ours, a finite length above 0,
// a free row, the speak data waits for that line's audio, the clock, a repeated store for that line and length.
/// The store's checks for `actual`; the clock when all pass.
fn store_check(object: Opaque, actual: f64, i: usize, saved: u64, state: &mut SpeakState) -> Option<u64> {
    let speaker = &STATE.speakers[i];
    if saved == 0
        || speaker.active_valid.get() == 0
        || speaker.active_serial.get() == 0
        || speaker.active_start_event.get() == 0
        || !actual.is_finite()
        || actual <= 0.0
        || STATE.ready.count.get() as usize == READY_LIMIT
        || !speak_state_read(object, state)
        || state.state != entity_speak_data::STATE_WAITING_FOR_AUDIO
        || state.page != speaker.active_page.get()
        || state.line != speaker.active_line.get()
        || state.start != speaker.active_start.get()
    {
        return None;
    }
    let clock = clock_read()?;
    let mismatched = speaker.ready_count.get() != 0
        && (speaker.ready_serial.get() != speaker.active_serial.get()
            || speaker.ready_start_event.get() != speaker.active_start_event.get()
            || speaker.ready_duration.get() != actual.to_bits());
    if mismatched {
        return None;
    }
    Some(clock)
}
