//! Locations of view entries, component fields and the live shot class.
use x4::data::{bullet, camera_view_entry, component, component_view_cache, view_entry_vector};

/// Published bank number.
pub const VIEW_INDEX: u32 = component::global::VIEW_CACHE_LATEST_INDEX.rva;
/// Stride of a camera table entry.
pub const ENTRY: usize = view_entry_vector::proposed::ENTRY_SIZE as usize;
/// Offset of the transform in an entry.
pub const ENTRY_POSE: usize = camera_view_entry::proposed::TRANSLATION;
/// Offset of the child vector.
pub const CHILDREN: usize = component_view_cache::proposed::CHILDREN;
/// Pointer to the pose in a view cache.
pub const BLOCK: usize = component_view_cache::proposed::POSE_BLOCK;
/// Component runtime identity.
pub const ID: usize = component::RUNTIME_ID.offset;
/// Class of a live shot.
pub const SHOT_VTABLE: u32 = bullet::global::VTABLE.rva;
