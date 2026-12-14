//! Engine facts used by display sampling and verification.
use x4::data::{camera, camera_view_bank, camera_view_entry, component, universe, view_entry_vector, zone};
use x4::{Address, image};

/// Zone class supplied to the override or the engine.
pub const ZONE: i32 = zone::CLASS_ID;
/// Byte offset of the Component::IsClass slot.
pub const IS_CLASS: usize = component::slot::IS_CLASS.offset();
/// Universe global in original build coordinates.
pub const UNIVERSE: u32 = universe::global::INSTANCE.rva;
/// Player's current camera.
pub const PLAYER: usize = universe::proposed::PLAYER_CAMERA;
/// Inline table of all cameras.
pub const CAMERAS: usize = universe::CAMERAS;
/// Number of cameras in the inline table.
pub const CAMERA_COUNT: usize = universe::proposed::CAMERA_COUNT.offset;
/// Last acceptable camera count.
pub const CAMERAS_MAX: usize = (CAMERA_COUNT - CAMERAS) / size_of::<Address>();
/// First view bank on a camera.
pub const TABLE: usize = camera::VIEW_BANKS;
/// Bytes per view bank.
pub const TABLE_STRIDE: u32 = camera::proposed::VIEW_BANK_BYTES;
/// Vector storage or pointer to heap entries.
pub const ENTRIES: usize = camera_view_bank::proposed::ENTRIES;
/// Allocated entry count.
pub const CAPACITY: usize = camera_view_bank::proposed::CAPACITY;
/// Live entry count.
pub const COUNT: usize = camera_view_bank::proposed::COUNT;
/// Exact capacity used for inline storage.
pub const INLINE: u32 = view_entry_vector::proposed::INLINE_CAPACITY;
/// Bytes per entry.
pub const ENTRY: usize = view_entry_vector::proposed::ENTRY_SIZE as usize;
/// First of the four pose rows inside one entry.
pub const ENTRY_POSE: usize = camera_view_entry::proposed::TRANSLATION;
/// First cached view on a component.
pub const CACHE: usize = component::VIEW_CACHE;
/// Distance between consecutive caches.
pub const STRIDE: usize = component::VIEW_CACHE_STRIDE;

/// Ordered image ranges, with lengths and digests from the shared C table.
pub fn pins() -> [u32; 5] {
    [
        camera::proposed::function::GET_CACHED_TRANSFORM.rva,
        camera::proposed::function::REFILL_VIEW_BANK.rva,
        camera::proposed::function::COMPUTE_EYE.rva,
        component::proposed::function::RENDER_WALK.rva,
        component::function::PROPAGATE_CACHE_FLAGS.rva,
    ]
}

/// Address of the universe pointer, resolved for the loaded build.
pub fn universe() -> Address {
    image::address(UNIVERSE)
}

/// Camera list element in the inline array.
pub fn camera_at(universe: Address, index: usize) -> Address {
    universe.offset(CAMERAS + index * size_of::<Address>())
}

/// Offset the component by its view cache and the unsigned bank product.
pub fn cache(object: Address, bank: u32) -> Address {
    object.offset(CACHE).offset(bank.wrapping_mul(STRIDE as u32) as usize)
}

/// Compute the camera table for a bank before sampling its fields.
pub fn table(camera: Address, bank: u32) -> Address {
    camera.offset(TABLE).offset(bank.wrapping_mul(TABLE_STRIDE) as usize)
}

/// Byte offset of the child vector in a cached view.
pub const CHILDREN: usize = x4::data::component_view_cache::proposed::CHILDREN;
/// Byte offset of the cached pose block.
pub const BLOCK: usize = x4::data::component_view_cache::proposed::POSE_BLOCK;
/// Byte offset of the component's runtime ID.
pub const ID: usize = component::RUNTIME_ID.offset;
/// First address outside the engine image.
pub const END: u32 = x4::data::image::rva::END;
/// Vtable used to recognize a station.
pub const STATION: u32 = x4::data::station::global::VTABLE.rva;
/// Vtable used to recognize build storage.
pub const STORAGE: u32 = x4::data::build_storage::global::VTABLE.rva;
/// Vtable used to recognize an extra large ship.
pub const XL: u32 = x4::data::ship_extra_large::global::VTABLE.rva;
/// Vtable used to recognize a large ship.
pub const LARGE: u32 = x4::data::ship_large::global::VTABLE.rva;

/// Address of the indexed object pointer in a child list.
pub fn child(begin: Address, index: u64) -> Address {
    begin.offset((index as usize).wrapping_mul(size_of::<Address>()))
}

/// Reject null and misaligned view blocks before the child's pose is sampled.
pub fn aligned(block: Address) -> bool {
    !block.is_null() && block.value() & 15 == 0
}

/// Read bank published by the move worker.
pub const VIEW_INDEX: u32 = component::global::VIEW_CACHE_LATEST_INDEX.rva;
/// A whole pose block, including the bytes after the four rows.
pub const BLOCK_BYTES: usize = x4::data::component_view_cache::proposed::POSE_BLOCK_SIZE as usize;
/// The eye matrix in the selected camera.
pub const EYE: usize = camera::EYE;
/// Size of the eye saved across rendering.
pub const EYE_BYTES: usize = camera::proposed::EYE_BYTES as usize;
/// Camera cache currently in use.
pub const BLOCKS: usize = camera::VIEW_BLOCK_CACHE;

/// Address of one pose inside a camera's view bank.
pub fn entry_pose(entries: Address, index: usize) -> Address {
    entries.offset(index * ENTRY + ENTRY_POSE)
}
