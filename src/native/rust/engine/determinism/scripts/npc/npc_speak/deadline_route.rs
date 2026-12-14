//! The audio-finished route: the stub in X4's speech ticker asks it whether X4's own deadline check ends the line
//! (1) or the audio's end does (0). Speech time answers when armed; else the older experiment for traced NPC
//! requests (in no session) records a row.
use x4::c::Opaque;
use x4::{Ordering, os};

use super::c_api;
use super::speak_data_read::{clock_read, entity_read, flags_read, ready_duration_read, speak_state_read};
use super::speakers_find::speaker_find;
use super::speech_time_route::{line_window, speech_time_route};
use super::state::STATE;
use super::types::{DEADLINE_LIMIT, DeadlineSample, SpeakState};

/// The speak data's state the experiment routes (a literal 5 in C: VOICED_LINE_PLAYING).
const EXPERIMENT_STATE: u32 = 5;

/// Whether X4's deadline check ends the line of `object` playing `audio` (C's npc_deadline_route).
pub fn deadline_route(object: Opaque, audio: Opaque) -> bool {
    if c_api::stats_active() == 0 || c_api::boot_phase() != 3 {
        return false;
    }
    if STATE.deadline.time_armed.load(Ordering::SeqCst) != 0 {
        return speech_time_route(object, audio);
    }
    experiment_route(object, audio)
}

/// The experiment: one row for a traced speaker whose ready audio length equals its line's duration.
fn experiment_route(object: Opaque, audio: Opaque) -> bool {
    let deadline = &STATE.deadline;
    deadline.seen.fetch_add(1, Ordering::SeqCst);
    if os::thread_id() != c_api::ui_thread() {
        deadline.foreign_thread.fetch_add(1, Ordering::SeqCst);
        return false;
    }
    let entity = match entity_read(object) {
        Some(entity) if entity != 0 => entity,
        _ => {
            c_api::interrupt_failure();
            return false;
        }
    };
    let owned = speaker_find(object, entity, false).filter(|&i| STATE.speakers[i].active_enqueue.get() != 0);
    let Some(i) = owned else {
        deadline.foreign.set(deadline.foreign.get().wrapping_add(1));
        return false;
    };
    let saved = c_api::world_identity_lookup(entity);
    let mut state = SpeakState::ZERO;
    let Some(clock) = experiment_line_read(object, audio, i, saved, &mut state) else {
        c_api::interrupt_failure();
        return false;
    };
    let Some(early) = line_window(state.duration, state.start, clock) else {
        c_api::interrupt_failure();
        return false;
    };
    let count = deadline.count.get() as usize;
    deadline.count.set(count as u32 + 1);
    let speaker = &STATE.speakers[i];
    let ordinal = deadline.calls.get().wrapping_add(1);
    deadline.calls.set(ordinal);
    let mut s = DeadlineSample::ZERO;
    s.tick = c_api::stats_issued();
    s.ordinal = ordinal;
    s.enqueue = speaker.active_enqueue.get();
    s.origin = speaker.active_origin.get();
    s.saved = saved;
    s.page = state.page;
    s.line = state.line;
    s.duration = state.duration;
    s.start = state.start;
    s.clock = clock;
    s.early = u32::from(early);
    deadline.samples.set_at(count, s);
    true
}

// C's order, each read only when the checks before it passed: the ready length is for the active line, a free
// row, the speak data plays that line, no flag, the clock, the audio's ready length equal to both durations.
/// The experiment's checks on the line of `object`; the clock when all pass.
fn experiment_line_read(
    object: Opaque,
    audio: Opaque,
    i: usize,
    saved: u64,
    state: &mut SpeakState,
) -> Option<u64> {
    let speaker = &STATE.speakers[i];
    if saved == 0
        || speaker.active_valid.get() == 0
        || speaker.ready_count.get() == 0
        || speaker.ready_serial.get() != speaker.active_serial.get()
        || speaker.ready_start_event.get() != speaker.active_start_event.get()
        || STATE.deadline.count.get() as usize == DEADLINE_LIMIT
        || !speak_state_read(object, state)
        || state.state != EXPERIMENT_STATE
        || state.page != speaker.active_page.get()
        || state.line != speaker.active_line.get()
        || state.start != speaker.active_start.get()
    {
        return None;
    }
    let flags = flags_read(object)?;
    if flags.iter().any(|&flag| flag != 0) {
        return None;
    }
    let clock = clock_read()?;
    if audio.is_null() {
        return None;
    }
    let ready = ready_duration_read(audio)?;
    if ready != state.duration || ready != speaker.ready_duration.get() {
        return None;
    }
    Some(clock)
}
