//! The remaining layout details of the two nested trees and the sound instance's linked objects.
use x4::data::{msvc_string, sound_definition, sound_instance, x4_tree_node};

/// A voice snapshot ends immediately after its OpenAL source identifier.
pub const RECORD: usize = sound_instance::SOURCE + size_of::<u32>();
/// The value in the outer map follows the two words of the definition key.
pub const INNER: usize = x4_tree_node::KEY + 2 * size_of::<usize>();
/// Definition names use a short string. Its length is relative to the start of the string object.
pub const NAME: usize = sound_definition::proposed::NAME_SIZE - msvc_string::proposed::LENGTH as usize;
/// The string object's capacity word, relative to the start of the string object.
pub const CAPACITY: usize = NAME + msvc_string::proposed::CAPACITY as usize;
/// The longest string kept inline in the string object (MSVC's small-string capacity).
pub const INLINE: u64 = 15;
/// Byte in the optional filter object reported by the census.
pub const FILTER_BYTE: usize = 0x20;
/// The emitter reference points this far inside the component.
pub const EMITTER_BASE: usize = 0x30;
