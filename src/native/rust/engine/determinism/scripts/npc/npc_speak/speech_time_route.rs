//! Speech on the game clock: X4's deadline check ends every eligible voiced line, so the line ends at start +
//! duration on the game clock on every client, not when one PC's sound ends. Eligible: state VOICED_LINE_PLAYING,
//! no timer or interruption flag, the audio's ready length equal to the duration, a sane clock. A flagged line
//! keeps X4's path; an unreadable or ineligible one is a failure (stop 120 at the next check).
use x4::c::{Opaque, c_uint};
use x4::data::entity_speak_data;
use x4::{Ordering, os};

use super::c_api;
use super::speak_data_read::{clock_read, entity_read, flags_read, ready_duration_read, speak_state_read};
use super::state::STATE;
use super::types::{FLAG_BYTES, SPEECH_TIME_RING, SpeakState, SpeechTimeRow, world_key};

/// The read parts of a line: its entity, speak state, flags, clock and the audio's ready length.
struct LineRead {
    /// The speaking entity's runtime ID.
    entity: u64,
    /// The speak data's state.
    state: SpeakState,
    /// The three flag bytes.
    flags: [u8; FLAG_BYTES],
    /// X4's unpaused real time (double bits).
    clock: u64,
    /// The audio's ready length (double bits).
    ready: u64,
}

/// Whether X4's deadline check ends the line of `object` playing `audio`: 1 with a SPEECH_TIME row (C's
/// speech_time_route; any thread: off the UI thread it is counted and goes on).
pub fn speech_time_route(object: Opaque, audio: Opaque) -> bool {
    let deadline = &STATE.deadline;
    if os::thread_id() != c_api::ui_thread() {
        deadline.time_foreign_thread.fetch_add(1, Ordering::SeqCst);
    }
    let Some(line) = line_read(object, audio) else {
        deadline.time_failures.fetch_add(1, Ordering::SeqCst);
        return false;
    };
    if line.flags.iter().any(|&flag| flag != 0) {
        deadline.time_flagged.fetch_add(1, Ordering::SeqCst);
        return false;
    }
    let state = &line.state;
    let playing = state.state == entity_speak_data::STATE_VOICED_LINE_PLAYING;
    let window = if !playing || line.ready != state.duration {
        None
    } else {
        line_window(state.duration, state.start, line.clock)
    };
    let Some(early) = window else {
        deadline.time_failures.fetch_add(1, Ordering::SeqCst);
        return false;
    };
    let mut klass: c_uint = world_key::NONE;
    let key = if line.entity != 0 { c_api::world_identity_key(line.entity, &mut klass) } else { 0 };
    if key == 0 {
        deadline.time_unportable.fetch_add(1, Ordering::SeqCst);
    }
    let row = SpeechTimeRow {
        tick: c_api::stats_issued(),
        key,
        duration: state.duration,
        start: state.start,
        clock: line.clock,
        page: state.page,
        line: state.line,
        klass: if key != 0 { klass } else { world_key::NONE },
        early: u32::from(early),
    };
    let published = deadline.time_published.load(Ordering::SeqCst);
    deadline.time_rows.set_at((published % SPEECH_TIME_RING as i64) as usize, row);
    deadline.time_published.fetch_add(1, Ordering::SeqCst);
    deadline.time_routed.fetch_add(1, Ordering::SeqCst);
    true
}

/// The line's reads in C's order; None at the first that fails (no audio counts as a failed read).
fn line_read(object: Opaque, audio: Opaque) -> Option<LineRead> {
    let entity = entity_read(object)?;
    let mut state = SpeakState::ZERO;
    if !speak_state_read(object, &mut state) {
        return None;
    }
    let flags = flags_read(object)?;
    let clock = clock_read()?;
    if audio.is_null() {
        return None;
    }
    let ready = ready_duration_read(audio)?;
    Some(LineRead { entity, state, flags, clock, ready })
}

// None unless all three are finite, the duration above 0, the clock not before the start and start + duration
// finite; else whether the clock is before start + duration. Compares and one add only, as C's.
/// The line's float checks over the bits of its duration, start and clock (doubles); Some(early) when it passes.
pub fn line_window(duration_bits: u64, start_bits: u64, clock_bits: u64) -> Option<bool> {
    let duration = f64::from_bits(duration_bits);
    let start = f64::from_bits(start_bits);
    let now = f64::from_bits(clock_bits);
    let end = start + duration;
    if !duration.is_finite() || duration <= 0.0 || !start.is_finite() || !now.is_finite() || now < start {
        return None;
    }
    if !end.is_finite() {
        return None;
    }
    Some(now < end)
}
