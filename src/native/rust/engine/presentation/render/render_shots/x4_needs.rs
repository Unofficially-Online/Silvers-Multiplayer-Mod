//! The display's view cache, the checked render entry and the guarded registry lookup.
use x4::data::{
    bullet, component, component_registry, component_view_cache, positional, universe_id, universe_id_map,
};
use x4::{Address, image};

use super::c_api;

/// Vtable of a live projectile.
pub const VTABLE: u32 = bullet::global::VTABLE.rva;
/// Positional draw entry in the projectile vtable.
pub const DRAW_SLOT: usize = positional::slot::DRAW.offset();
/// Target of the positional draw entry.
pub const DRAW: u32 = positional::proposed::function::DRAW.rva;
/// Source component stored in a projectile.
pub const SOURCE: usize = bullet::SOURCE_WEAPON;
/// Cached component parent.
pub const PARENT: usize = component::PARENT.offset;
/// Runtime identity field.
pub const ID: usize = component::RUNTIME_ID.offset;
/// The view bank's block pointer.
pub const BLOCK: usize = component_view_cache::proposed::POSE_BLOCK;
/// Number of bytes copied before publishing a private block.
pub const BLOCK_BYTES: usize = component_view_cache::proposed::POSE_BLOCK_SIZE as usize;
/// Component registry pointer.
pub const REGISTRY: u32 = universe_id::global::MAP.rva;
/// First block pointer in the registry.
pub const BLOCKS: usize = component_registry::BLOCKS;
/// A registry sample contains all three entries and their validity data.
pub const BUCKET_BYTES: usize = component_registry::proposed::BUCKET_SIZE as usize;

/// The three ranges pinned in the C table, in the original order.
pub fn pins() -> [u32; 3] {
    [bullet::function::MOVE.rva, universe_id_map::function::FIND.rva, DRAW]
}

/// Resolve the table before adding the slot offset.
pub fn draw_entry() -> Address {
    image::address(VTABLE).offset(DRAW_SLOT)
}

/// Read a complete native integer from the one local bucket copy.
fn bytes<const N: usize>(bucket: &[u8; BUCKET_BYTES], offset: usize) -> [u8; N] {
    bucket[offset..offset + N].try_into().expect("registry word")
}

/// A live slot needs both its flag bits and the requested generation.
fn decode(bucket: &[u8; BUCKET_BYTES], entry: usize, id: u64) -> Option<Address> {
    use component_registry::proposed::{BUCKET_FLAGS, BUCKET_GENERATIONS, SLOT_LIVE};

    let flags = u32::from_ne_bytes(bytes(bucket, BUCKET_FLAGS));
    let generation = u16::from_ne_bytes(bytes(bucket, BUCKET_GENERATIONS + entry * size_of::<u16>()));
    let nibble = flags >> (16 + 4 * entry);
    let requested = (id >> universe_id::proposed::GENERATION_SHIFT) as u16;
    if nibble & SLOT_LIVE != SLOT_LIVE || generation != requested {
        return None;
    }
    Some(Address::new(usize::from_ne_bytes(bytes(bucket, entry * size_of::<Address>()))))
}

/// Follow the registry through sample_read, preserving the single guarded read of the whole bucket.
pub fn live(id: u64) -> Option<Address> {
    use universe_id_map::proposed::{BLOCK_COUNT, BLOCK_SHIFT, BLOCK_SLOT_MASK, ENTRIES_PER_BUCKET};

    let slot = id as u32 & universe_id::INDEX_MASK;
    if slot == 0 || c_api::base().is_null() {
        return None;
    }
    let map = c_api::pointer(image::address(REGISTRY)).filter(|p| !p.is_null())?;
    let index = slot - 1;
    let b = index >> BLOCK_SHIFT;
    let local = index & BLOCK_SLOT_MASK;
    let bucket = local / ENTRIES_PER_BUCKET;
    let entry = local % ENTRIES_PER_BUCKET;
    if b >= BLOCK_COUNT {
        return None;
    }
    let at = map.offset(BLOCKS + b as usize * size_of::<Address>());
    let block = c_api::pointer(at).filter(|p| !p.is_null())?;
    let data = c_api::bucket(block.offset(bucket as usize * BUCKET_BYTES))?;
    decode(&data, entry as usize, id)
}
