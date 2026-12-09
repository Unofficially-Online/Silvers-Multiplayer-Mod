//! A delivery's identity: its source's portable key and class, and both vtables' RVAs.
use x4::Address;
use x4::c::Opaque;
use x4::data::event_source::proposed as event_source;

use super::c_api;

/// What a delivery is, as two clients name it alike.
#[derive(Clone, Copy)]
pub struct Identity {
    /// The source's portable key, or its vtable RVA when it has none.
    pub key: u64,
    /// The key's class (world identity's saved, created or none).
    pub key_class: u32,
    /// The source's vtable RVA.
    pub source_type: u32,
    /// The event's vtable RVA.
    pub event_type: u32,
}

/// The source's and event's identity read with the guarded sample read; None when any read fails.
/// Reads in C's order: source vtable, source ID, (event present), event vtable.
pub fn identity_find(source: Opaque, event: Opaque) -> Option<Identity> {
    let source_at = Address::new(source.value());
    let source_vtable = c_api::sample_u64(source_at)?;
    let runtime = c_api::sample_u64(source_at.offset(event_source::ID))?;
    if event.is_null() {
        return None;
    }
    let event_vtable = c_api::sample_u64(Address::new(event.value()))?;
    let source_type = c_api::rva_in_image(source_vtable);
    let event_type = c_api::rva_in_image(event_vtable);
    let mut key_class = c_api::world_key_none();
    let mut key = if runtime != 0 { c_api::world_identity_key(runtime, &mut key_class) } else { 0 };
    if key == 0 {
        key_class = c_api::world_key_none();
        key = u64::from(source_type);
    }
    Some(Identity { key, key_class, source_type, event_type })
}
