//! Guarded reads of X4's speak data, its entity, the clock and the audio objects the observers record.
use x4::c::Opaque;
use x4::data::{audio_source, component, entity_speak_data, sound_manager, timer_base};
use x4::{Address, image};

use super::types::{FLAG_BYTES, SpeakState};

/// The speak data object's address.
fn at(object: Opaque) -> Address {
    Address::new(object.value())
}

/// The speak data's state, field by field in C's order; false at the first unreadable field, the fields read
/// before it kept (C's npc_speak_read).
pub fn speak_state_read(object: Opaque, out: &mut SpeakState) -> bool {
    let p = at(object);
    let Some(state) = p.offset(entity_speak_data::STATE).read::<u32>() else { return false };
    out.state = state;
    let Some(handle) = p.offset(entity_speak_data::VOICE_HANDLE).read::<u32>() else { return false };
    out.handle = handle;
    let Some(duration) = p.offset(entity_speak_data::DURATION).read::<u64>() else { return false };
    out.duration = duration;
    let Some(start) = p.offset(entity_speak_data::LINE_START).read::<u64>() else { return false };
    out.start = start;
    let Some(page) = p.offset(entity_speak_data::PAGE).read::<u32>() else { return false };
    out.page = page;
    let Some(line) = p.offset(entity_speak_data::LINE).read::<u32>() else { return false };
    out.line = line;
    true
}

/// The speaking entity's runtime ID (C's `read_local(self + 8, &entity, 8)`); None when unreadable.
pub fn entity_read(object: Opaque) -> Option<u64> {
    at(object).offset(entity_speak_data::ENTITY_ID).read::<u64>()
}

/// The line's three flag bytes (interrupted, timer, subtitle); None when unreadable.
pub fn flags_read(object: Opaque) -> Option<[u8; FLAG_BYTES]> {
    at(object).offset(entity_speak_data::FLAGS).read::<[u8; FLAG_BYTES]>()
}

/// X4's unpaused real time (double bits); None when unreadable.
pub fn clock_read() -> Option<u64> {
    image::read_global::<u64>(&timer_base::global::UNPAUSED_REAL_TIME)
}

/// The sound manager's enabled byte: None when the instance or the byte is unreadable or there is no instance
/// (C's three reads in order).
pub fn audio_enabled_read() -> Option<u8> {
    let audio = image::read_global::<usize>(&sound_manager::global::INSTANCE)?;
    if audio == 0 {
        return None;
    }
    Address::new(audio).offset(sound_manager::ENABLED).read::<u8>()
}

/// The audio source's ready length (double bits); None when unreadable.
pub fn ready_duration_read(audio: Opaque) -> Option<u64> {
    at(audio).offset(audio_source::READY_DURATION).read::<u64>()
}

/// A component's runtime ID (C's x4_component_read_runtime_id_at); None when unreadable.
pub fn runtime_id_read(entity: Opaque) -> Option<u64> {
    at(entity).offset(component::RUNTIME_ID.offset()).read::<u64>()
}
