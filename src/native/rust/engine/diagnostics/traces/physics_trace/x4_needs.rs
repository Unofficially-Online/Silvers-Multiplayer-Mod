//! Physics facts for guarded reads and the three original callbacks.
use x4::data::{contact_listener::proposed::function, physics_scene, physics_system};
use x4::mem::Plain;
use x4::{Address, image};

use super::c_api as c;

pub use x4::data::jolt_body::proposed as body;
pub use x4::data::jolt_compound_shape::proposed as compound;
pub use x4::data::jolt_contact_manifold::proposed as manifold;
pub use x4::data::jolt_motion_properties::proposed as motion;
pub use x4::data::jolt_shape::proposed as shape;
pub use x4::data::jolt_sub_shape::proposed as child;
pub use x4::data::physics_system as system;

/// Pinned call inside the scene step.
pub const CALL: u32 = physics_scene::site::STEP_UPDATE_CALL_SITE.rva;
/// Original physics step.
pub const UPDATE: u32 = physics_system::function::UPDATE.rva;
/// Listener for new contacts.
pub const ADDED: u32 = function::ON_CONTACT_ADDED.rva;
/// Listener for existing contacts.
pub const PERSISTED: u32 = function::ON_CONTACT_PERSISTED.rva;
/// Runtime ID in the owning component.
pub const RUNTIME: usize = x4::data::component::RUNTIME_ID.offset;
/// The two physics records of the owning component.
pub const RECORDS: usize = x4::data::destructible::PHYSICS_RECORDS;
/// Width copied from the body and its motion properties.
pub const HEAD: usize = 0x80;
/// Angular velocity follows the linear velocity vector.
pub const ANGULAR: usize = 0x10;
/// Number of bytes per child in a compound.
pub const STRIDE: usize = compound::SUB_SHAPE_SIZE as usize;
/// Child header including the runtime identity of the part.
pub const CHILD_HEAD: usize = 0x30;
/// Runtime identity in the extended child header.
pub const PART: usize = 0x28;
/// Mask removing the sequence bits from the body ID.
pub const INDEX_MASK: u32 = x4::data::jolt_body_id::proposed::INDEX_MASK;
/// Tagged slots indicate a free body.
pub const FREE: usize = x4::data::jolt_body_manager::proposed::FREE_SLOT_BIT as usize;
/// The contact cache invalidation flag is absent from the identity digest.
pub const INVALIDATE: u8 = 8;

/// Follow the diagnostic reader, including any fixture substitutions.
pub fn copy<T: Plain>(at: Address, out: &mut T) -> bool {
    c::created_read(at, core::ptr::from_mut(out).cast(), size_of::<T>()) != 0
}

/// Distinguish failed reads from successful reads of zero.
pub fn read<T: Plain + Default>(at: Address) -> Option<T> {
    let mut value = T::default();
    copy(at, &mut value).then_some(value)
}

/// Read a non-null link.
pub fn link(at: Address) -> Option<Address> {
    read::<Address>(at).filter(|v| !v.is_null())
}

/// The original scenes are looked up in their pinned order.
pub fn scene(i: u32) -> Option<Address> {
    link(image::address(c::scene_rva(i)))
}

/// System owned by a scene.
pub fn owner(scene: Address) -> Option<Address> {
    read(scene.offset(physics_scene::proposed::SYSTEM))
}

/// Slice already copied from the image, including possibly unaligned fields.
pub fn bytes<const N: usize>(raw: &[u8], at: usize) -> [u8; N] {
    raw[at..at + N].try_into().expect("field inside copied header")
}

/// Decode a packed 32-bit field.
pub fn word(raw: &[u8], at: usize) -> u32 {
    u32::from_le_bytes(bytes(raw, at))
}

/// Decode a packed 64-bit field.
pub fn long(raw: &[u8], at: usize) -> u64 {
    u64::from_le_bytes(bytes(raw, at))
}

/// Read an embedded address from a copied record.
pub fn pointer(raw: &[u8], at: usize) -> Address {
    Address::new(usize::from_le_bytes(bytes(raw, at)))
}

/// Decode an array of consecutive words.
pub fn words<const N: usize>(raw: &[u8], at: usize) -> [u32; N] {
    core::array::from_fn(|i| word(raw, at + i * size_of::<u32>()))
}
