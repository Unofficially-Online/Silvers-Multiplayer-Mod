//! SpeakNextLine observed: one row each time X4 starts a line for a speaker we traced, the speaker's active line
//! linked to its request for the finish, ready and deadline observers. Playback and timing are unchanged: X4's
//! SpeakNextLine runs exactly once on every path.
use x4::c::Opaque;
use x4::{Address, Ordering, os};

use super::c_api;
use super::speak_data_read::{clock_read, entity_read, speak_state_read};
use super::speakers_find::speaker_find;
use super::state::STATE;
use super::types::{SPEAK_LIMIT, SpeakFn, SpeakSample};

/// X4's `original` on `object` observed; `rng` the thread's RNG word (read before and after), `caller` the return
/// RVA (C's npc_speak_observe).
pub fn speak_observe(original: SpeakFn, object: Opaque, rng: Address, caller: u64) {
    if c_api::stats_active() == 0 || c_api::boot_phase() != 3 {
        original(object);
        return;
    }
    STATE.speak.seen.fetch_add(1, Ordering::SeqCst);
    if os::thread_id() != c_api::ui_thread() {
        STATE.speak.foreign_thread.fetch_add(1, Ordering::SeqCst);
        original(object);
        return;
    }
    let entity = match entity_read(object) {
        Some(entity) if entity != 0 => entity,
        _ => {
            c_api::interrupt_failure();
            original(object);
            return;
        }
    };
    let Some(i) = speaker_find(object, entity, false) else {
        STATE.speak.unowned.fetch_add(1, Ordering::SeqCst);
        original(object);
        return;
    };
    let speaker = &STATE.speakers[i];
    if speaker.enqueue.get() == 0 {
        speaker.active_enqueue.set(0);
        speaker.active_origin.set(0);
        speaker.active_valid.set(0);
        STATE.speak.unowned.fetch_add(1, Ordering::SeqCst);
        original(object);
        return;
    }
    let count = STATE.speak.count.get() as usize;
    if count == SPEAK_LIMIT || rng.is_null() {
        c_api::interrupt_failure();
        original(object);
        return;
    }
    STATE.speak.count.set(count as u32 + 1);
    let mut s = SpeakSample::ZERO;
    s.tick = c_api::stats_issued();
    let ordinal = STATE.speak.calls.get().wrapping_add(1);
    STATE.speak.calls.set(ordinal);
    s.ordinal = ordinal;
    s.entity = entity;
    s.saved = c_api::world_identity_lookup(entity);
    s.caller = caller;
    s.action = c_api::npc_action_ordinal();
    s.exec = c_api::npc_exec_ordinal();
    s.enqueue = speaker.enqueue.get();
    s.origin = speaker.origin.get();
    let request_serial = speaker.request_serial.get();
    if speaker.active_enqueue.get() != s.enqueue {
        speaker.active_valid.set(0);
    }
    speaker.active_enqueue.set(s.enqueue);
    speaker.active_origin.set(s.origin);
    speaker.active_serial.set(request_serial);
    speaker.active_start_event.set(s.ordinal);
    speaker.ready_count.set(0);
    let clock = if s.saved != 0 && speak_state_read(object, &mut s.a) { clock_read() } else { None };
    match clock {
        Some(clock) => s.clock = clock,
        None => c_api::interrupt_failure(),
    }
    s.before = c_api::rng_word(rng);
    STATE.speak.samples.set_at(count, s);
    original(object);
    s.after = c_api::rng_word(rng);
    let ended = speak_state_read(object, &mut s.b) && entity_read(object) == Some(entity);
    STATE.speak.samples.set_at(count, s);
    if !ended {
        c_api::interrupt_failure();
    } else if speaker.request_serial.get() == request_serial && speaker.active_enqueue.get() == s.enqueue {
        speaker.active_start.set(s.b.start);
        speaker.active_page.set(s.b.page);
        speaker.active_line.set(s.b.line);
        speaker.active_valid.set(1);
    } else {
        // A reentrant replacement cannot masquerade as this start.
        c_api::interrupt_failure();
    }
}
