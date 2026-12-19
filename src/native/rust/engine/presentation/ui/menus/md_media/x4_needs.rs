//! The parameters copied from the interaction descriptor into a player-interaction event.
use x4::Address;
use x4::data::{notification, script_value};

/// The first parameter points to a script value (C: mdv_actor_parameter).
const FIRST_PARAMETER: usize = 16;
/// The second parameter (the event's param2) points to a script value too (C: MDV_SECOND_PARAMETER).
const SECOND_PARAMETER: usize = 24;
/// A component value stores its runtime ID after the tag and alignment padding.
const COMPONENT_ID: usize = 8;
/// A Lua ID that names an MD cue becomes a value of this kind, with the cue's ID where a component keeps its own.
const KIND_CUE: u32 = 0x12;
/// A Lua string becomes a value of this kind, pointing to a counted string object.
const KIND_TEXT: u32 = 0x54;
/// The string object's text: the standard string after the count, the two list links and the text's hash.
const TEXT: usize = 0x20;
/// The standard string's length in bytes.
const TEXT_LENGTH: usize = 0x30;
/// The standard string's room (its capacity in bytes).
const TEXT_ROOM: usize = 0x38;
/// A room up to this keeps the characters inside the string itself, a larger one points to them.
const TEXT_INLINE_ROOM: u64 = 15;
/// The name of a mission offer's interaction (the target monitor's; md.Conversations accepts its param2's offer).
pub const OFFER_INTERACTION: &[u8; 24] = b"missionoffer interaction";

/// Lists and text values cannot identify the caller.
pub fn actor(note: Address) -> Option<u64> {
    let interaction = note.offset(notification::INTERACTION).read::<Address>()?;
    if interaction.is_null() {
        return None;
    }
    let value = interaction.offset(FIRST_PARAMETER).read::<Address>()?;
    if value.is_null() || value.read::<u32>()? != script_value::proposed::KIND_COMPONENT {
        return None;
    }
    value.offset(COMPONENT_ID).read::<u64>()
}

/// A mission offer's interaction: its first parameter the text 'missionoffer interaction', its second a cue (the
/// offer's); the cue's ID, None for every other interaction (C: mdv_offer_parameter).
pub fn offer(interaction: Address) -> Option<u64> {
    let name = interaction.offset(FIRST_PARAMETER).read::<Address>()?;
    let cue = interaction.offset(SECOND_PARAMETER).read::<Address>()?;
    if name.is_null() || cue.is_null() || name.read::<u32>()? != KIND_TEXT {
        return None;
    }
    let text = name.offset(COMPONENT_ID).read::<Address>()?;
    if text.is_null() || text.offset(TEXT_LENGTH).read::<u64>()? != OFFER_INTERACTION.len() as u64 {
        return None;
    }
    let room = text.offset(TEXT_ROOM).read::<u64>()?;
    let chars =
        if room > TEXT_INLINE_ROOM { text.offset(TEXT).read::<Address>()? } else { text.offset(TEXT) };
    if chars.is_null() {
        return None;
    }
    offer_of(
        KIND_TEXT,
        &chars.read::<[u8; 24]>()?,
        cue.read::<u32>()?,
        cue.offset(COMPONENT_ID).read::<u64>()?,
    )
}

/// The decision on what was read: the text's kind and characters, the second value's kind and ID.
fn offer_of(name_kind: u32, name: &[u8; 24], cue_kind: u32, cue: u64) -> Option<u64> {
    (name_kind == KIND_TEXT && name == OFFER_INTERACTION && cue_kind == KIND_CUE && cue != 0).then_some(cue)
}

/// Only an offer's interaction names a cue to accept.
#[cfg(test)]
mod tests {
    use super::{OFFER_INTERACTION, offer_of};

    /// An offer's interaction names its cue; another name, a component (an actor) or no ID does not.
    #[test]
    fn offer_interaction_only() {
        assert_eq!(offer_of(0x54, OFFER_INTERACTION, 0x12, 673_022), Some(673_022));
        assert_eq!(offer_of(0x54, b"encyclopedia interaction", 0x12, 673_022), None);
        assert_eq!(offer_of(0x0a, OFFER_INTERACTION, 0x12, 673_022), None);
        assert_eq!(offer_of(0x54, OFFER_INTERACTION, 0x0a, 673_022), None);
        assert_eq!(offer_of(0x54, OFFER_INTERACTION, 0x12, 0), None);
    }
}
