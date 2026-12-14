//! The speech request entry observed: a request by a traced NPC action is one row and makes its speaker ours
//! (request serial, enqueue, origin); a request by any other caller clears the speaker's NPC owner first, as the
//! call may speak at once. A refused request puts the speaker back when no newer request replaced it. X4's entry
//! runs exactly once on every path.
use x4::c::Opaque;
use x4::data::speak_line;
use x4::{Address, os};

use super::c_api;
use super::speak_data_read::{entity_read, runtime_id_read};
use super::speakers_find::speaker_find;
use super::state::{EMPTY_ENQUEUE, STATE};
use super::types::{ENQUEUE_LIMIT, ENQUEUE_LINES, EnqueueFn};

/// One call of the request entry: X4's eight arguments as it passed them.
#[derive(Clone, Copy)]
pub struct EnqueueCall {
    /// The speak data.
    pub object: Opaque,
    /// The vector of line records {begin, end, capacity}.
    pub vector: Opaque,
    /// The request's priority.
    pub priority: i32,
    /// Whether it interrupts the current line.
    pub interrupt: u8,
    /// The entity spoken to (may be none).
    pub recipient: Opaque,
    /// The entity the line is about (may be none).
    pub source: Opaque,
    /// The request's flags.
    pub flags: u32,
    /// The text argument.
    pub text: Opaque,
}

impl EnqueueCall {
    /// X4's `original` with these arguments: its answer.
    fn run(&self, original: EnqueueFn) -> u8 {
        original(
            self.object,
            self.vector,
            self.priority,
            self.interrupt,
            self.recipient,
            self.source,
            self.flags,
            self.text,
        )
    }
}

/// `entity`'s saved ID into `saved` (0 for none); false when the entity is unreadable or has no saved ID (C's
/// npc_enqueue_recipient).
fn recipient_saved(entity: Opaque, saved: &mut u64) -> bool {
    *saved = 0;
    if entity.value() == 0 {
        return true;
    }
    let id = match runtime_id_read(entity) {
        Some(id) if id != 0 => id,
        _ => return false,
    };
    *saved = c_api::world_identity_lookup(id);
    *saved != 0
}

/// The next request serial (C's `++npc_request_serial`; a lifetime guard only, never a seed).
fn serial_next() -> u64 {
    let serial = STATE.request_serial.get().wrapping_add(1);
    STATE.request_serial.set(serial);
    serial
}

/// X4's `original` for `call` observed, `rng` the thread's RNG word (C's npc_enqueue_observe).
pub fn enqueue_observe(original: EnqueueFn, call: &EnqueueCall, rng: Address) -> u8 {
    if c_api::stats_active() == 0 || c_api::boot_phase() != 3 || os::thread_id() != c_api::ui_thread() {
        return call.run(original);
    }
    if c_api::npc_speech_owned() == 0 {
        let found = match entity_read(call.object) {
            Some(entity) if entity != 0 => speaker_find(call.object, entity, false),
            _ => None,
        };
        let Some(i) = found else { return call.run(original) };
        let speaker = &STATE.speakers[i];
        let previous = speaker.copy();
        let serial = serial_next();
        speaker.request_serial.set(serial);
        speaker.enqueue.set(0);
        speaker.origin.set(0);
        let result = call.run(original);
        if result == 0 && speaker.request_serial.get() == serial {
            speaker.set_copy(&previous);
        }
        return result;
    }
    let line = speak_line::SIZE as usize;
    let count = STATE.enqueue.count.get() as usize;
    let entity = if count == ENQUEUE_LIMIT || rng.is_null() { None } else { entity_read(call.object) };
    let span = match entity {
        Some(entity) if entity != 0 => Address::new(call.vector.value()).read::<[usize; 3]>(),
        _ => None,
    };
    let lines = match span {
        Some([begin, end, capacity])
            if end >= begin
                && capacity >= end
                && (end - begin) % line == 0
                && (end - begin) / line <= ENQUEUE_LINES =>
        {
            Some((begin, (end - begin) / line))
        }
        _ => None,
    };
    let (Some(entity), Some((begin, lines))) = (entity, lines) else {
        c_api::interrupt_failure();
        return call.run(original);
    };
    let Some(i) = speaker_find(call.object, entity, true) else {
        c_api::interrupt_failure();
        return call.run(original);
    };
    STATE.enqueue.count.set(count as u32 + 1);
    let mut s = EMPTY_ENQUEUE;
    s.tick = c_api::stats_issued();
    let ordinal = STATE.enqueue.calls.get().wrapping_add(1);
    STATE.enqueue.calls.set(ordinal);
    s.ordinal = ordinal;
    s.action = c_api::npc_speech_owner_ordinal();
    s.exec = c_api::npc_exec_ordinal();
    s.saved = c_api::world_identity_lookup(entity);
    s.priority = call.priority;
    s.interrupt = u32::from(call.interrupt);
    s.flags = call.flags;
    s.count = lines as u32;
    let [recipient, source] = &mut s.recipients;
    if s.saved == 0 || !recipient_saved(call.recipient, recipient) || !recipient_saved(call.source, source) {
        c_api::interrupt_failure();
    }
    for (k, slot) in s.lines.iter_mut().enumerate().take(lines) {
        match Address::new(begin + k * line).read::<[u32; 2]>() {
            Some(id) => *slot = id,
            None => c_api::interrupt_failure(),
        }
    }
    let speaker = &STATE.speakers[i];
    let previous = speaker.copy();
    let serial = serial_next();
    speaker.object.set(call.object);
    speaker.entity.set(entity);
    speaker.request_serial.set(serial);
    speaker.enqueue.set(s.ordinal);
    speaker.origin.set(s.action);
    s.before = c_api::rng_word(rng);
    STATE.enqueue.samples.set_at(count, s);
    s.result = u32::from(call.run(original));
    s.after = c_api::rng_word(rng);
    STATE.enqueue.samples.set_at(count, s);
    if s.result == 0 && speaker.request_serial.get() == serial {
        speaker.set_copy(&previous);
    }
    s.result as u8
}
