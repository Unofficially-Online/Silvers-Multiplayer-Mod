//! The parameter copied from the interaction descriptor into a player-interaction event.
use x4::Address;
use x4::data::{notification, script_value};

/// The first parameter points to a script value (C: mdv_actor_parameter).
const FIRST_PARAMETER: usize = 16;
/// A component value stores its runtime ID after the tag and alignment padding.
const COMPONENT_ID: usize = 8;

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
