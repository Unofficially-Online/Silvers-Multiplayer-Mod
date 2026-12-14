//! OnSpeakFinished observed: one row when a traced speaker's line ends (its state, the clock, the sound manager's
//! enabled byte and the line's three flag bytes); the old line is retired before X4's completion can start
//! another (the pending request stays). X4's OnSpeakFinished runs exactly once on every path.
use x4::c::Opaque;
use x4::{Address, Ordering, os};

use super::c_api;
use super::speak_data_read::{audio_enabled_read, clock_read, entity_read, flags_read, speak_state_read};
use super::speakers_find::speaker_find;
use super::state::STATE;
use super::types::{FINISH_LIMIT, FinishFn, FinishSample};

/// X4's `original` on `object` observed; `rng` the thread's RNG word (read before and after), `caller` the return
/// RVA (C's npc_finish_observe).
pub fn finish_observe(original: FinishFn, object: Opaque, interrupted: u8, rng: Address, caller: u64) {
    if c_api::stats_active() == 0 || c_api::boot_phase() != 3 {
        original(object, interrupted);
        return;
    }
    STATE.finish.seen.fetch_add(1, Ordering::SeqCst);
    if os::thread_id() != c_api::ui_thread() {
        STATE.finish.foreign_thread.fetch_add(1, Ordering::SeqCst);
        original(object, interrupted);
        return;
    }
    let entity = match entity_read(object) {
        Some(entity) if entity != 0 => entity,
        _ => {
            c_api::interrupt_failure();
            original(object, interrupted);
            return;
        }
    };
    let owned = speaker_find(object, entity, false).filter(|&i| STATE.speakers[i].active_enqueue.get() != 0);
    let Some(i) = owned else {
        STATE.finish.unowned.fetch_add(1, Ordering::SeqCst);
        original(object, interrupted);
        return;
    };
    let count = STATE.finish.count.get() as usize;
    if count == FINISH_LIMIT || rng.is_null() {
        c_api::interrupt_failure();
        original(object, interrupted);
        return;
    }
    STATE.finish.count.set(count as u32 + 1);
    let speaker = &STATE.speakers[i];
    let mut s = FinishSample::ZERO;
    s.tick = c_api::stats_issued();
    let ordinal = STATE.finish.calls.get().wrapping_add(1);
    STATE.finish.calls.set(ordinal);
    s.ordinal = ordinal;
    s.saved = c_api::world_identity_lookup(entity);
    s.enqueue = speaker.active_enqueue.get();
    s.origin = speaker.active_origin.get();
    s.interrupted = u32::from(interrupted);
    s.caller = caller;
    if !finish_details_read(object, &mut s) {
        c_api::interrupt_failure();
    }
    speaker.active_enqueue.set(0);
    speaker.active_origin.set(0);
    speaker.active_valid.set(0);
    s.before = c_api::rng_word(rng);
    STATE.finish.samples.set_at(count, s);
    original(object, interrupted);
    s.after = c_api::rng_word(rng);
    STATE.finish.samples.set_at(count, s);
}

/// The row's state, clock, audio byte and flags, in C's order (the state and clock kept as far as they were read);
/// false at the first failed check.
fn finish_details_read(object: Opaque, s: &mut FinishSample) -> bool {
    if s.saved == 0 || s.enqueue == 0 || !speak_state_read(object, &mut s.state) {
        return false;
    }
    let Some(clock) = clock_read() else { return false };
    s.clock = clock;
    let Some(enabled) = audio_enabled_read() else { return false };
    let Some(flags) = flags_read(object) else { return false };
    s.audio = u32::from(enabled);
    s.flags = flags.map(u32::from);
    true
}
