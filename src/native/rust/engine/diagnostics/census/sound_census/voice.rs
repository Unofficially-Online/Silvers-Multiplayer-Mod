//! Decode the voice in one guarded snapshot before following optional emitter, filter and definition links.
use x4::Address;
use x4::data::{component, sound_definition, sound_instance as field};

use super::types::{NAME, Voice};
use super::{levels, open_al, x4_needs as layout};

/// Resolve the inline or external name. Never use the untrusted length as a buffer size.
fn name_bytes(definition: Address) -> Option<[u8; NAME]> {
    if definition.is_null() {
        return None;
    }
    let size = definition.offset(sound_definition::proposed::NAME_SIZE).read::<u64>()?;
    let capacity = definition.offset(layout::CAPACITY).read::<u64>()?;
    if size == 0 {
        return None;
    }
    let mut at = definition.offset(layout::NAME);
    if capacity > layout::INLINE {
        at = at.read::<Address>()?;
        if at.is_null() {
            return None;
        }
    }
    let mut bytes = [0; NAME];
    let text = &mut bytes[..(size as usize).min(NAME - 1)];
    if !at.read_into(text) {
        return None;
    }
    for c in text {
        if !c.is_ascii_alphanumeric() && *c != b'_' {
            *c = b'_';
        }
    }
    Some(bytes)
}

/// A missing or unreadable definition has the same one-character name.
fn name(definition: Address) -> [u8; NAME] {
    name_bytes(definition).unwrap_or_else(|| {
        let mut bytes = [0; NAME];
        bytes[0] = b'-';
        bytes
    })
}

/// Reject null and foreign records before querying OpenAL. A failed optional read leaves its field zero.
pub fn read(at: Address, vtable: Address) -> Option<Voice> {
    use field::proposed as detail;
    if at.is_null() {
        return None;
    }
    let data = at.read::<[u8; layout::RECORD]>()?;
    let address = |offset: usize| {
        Address::new(usize::from_ne_bytes(data[offset..offset + 8].try_into().expect("address")))
    };
    let word = |offset: usize| u32::from_ne_bytes(data[offset..offset + 4].try_into().expect("word"));
    let value = |offset| f32::from_bits(word(offset));
    if address(0) != vtable {
        return None;
    }
    let filter = address(field::FILTER);
    let emitter = address(field::EMITTER);
    let definition = address(field::DEFINITION);
    let mut voice = Voice {
        dim: if data[field::THREE_D] == 0 { 2 } else { 3 },
        mode: word(field::POSITIONAL_MODE),
        flags: word(field::FLAGS),
        state: word(detail::STATE),
        var: value(detail::VARIATION),
        att: value(detail::ATTENUATION),
        fade: value(detail::FADE),
        vol: value(detail::VOLUME),
        ..Voice::EMPTY
    };
    if !filter.is_null() {
        voice.filter = filter.offset(layout::FILTER_BYTE).read().unwrap_or(0);
    }
    if emitter.value() > layout::EMITTER_BASE {
        let base = Address::new(emitter.value() - layout::EMITTER_BASE);
        voice.emitter = base.offset(component::RUNTIME_ID.offset).read().unwrap_or(0);
    }
    voice.name = name(definition);
    let source = word(field::SOURCE);
    voice.gain = open_al::gain(source);
    voice.pos = open_al::distance(source, voice.dim);
    voice.eff = if voice.mode == 1 && voice.pos >= 0.0 && voice.gain > 0.0 && !definition.is_null() {
        levels::effective(definition, value(field::RANGE), voice.gain, voice.pos)
    } else {
        voice.gain
    };
    Some(voice)
}
