//! The speaker table: a speak data and entity to its entry.
use x4::c::Opaque;

use super::state::STATE;
use super::types::SPEAKERS;

/// The entry of `object` speaking for `entity`; with `create`, else the first free entry (C's npc_speaker_find).
pub fn speaker_find(object: Opaque, entity: u64, create: bool) -> Option<usize> {
    let mut empty = None;
    for (i, speaker) in STATE.speakers[..SPEAKERS].iter().enumerate() {
        if speaker.object.get().is_null() && empty.is_none() {
            empty = Some(i);
        }
        if speaker.object.get() == object && speaker.entity.get() == entity {
            return Some(i);
        }
    }
    if create { empty } else { None }
}
