//! X4 facts used to identify ships and to find the currently published view.
use x4::data::{
    component, component_view_cache, ship, ship_extra_large, ship_extra_small, ship_large, ship_medium,
    ship_small, view_entry_vector, zone,
};
use x4::{Address, image};

/// The view bank selected by the move worker.
pub const VIEW_INDEX: u32 = component::global::VIEW_CACHE_LATEST_INDEX.rva;
/// The block pointer in a view-cache entry.
pub const BLOCK_OFFSET: usize = component_view_cache::proposed::POSE_BLOCK;
/// Bytes copied as one view block.
pub const BLOCK_BYTES: usize = component_view_cache::proposed::POSE_BLOCK_SIZE as usize;
/// A camera chain entry includes a component key followed by a four-row pose.
pub const ENTRY: usize = view_entry_vector::proposed::ENTRY_SIZE as usize;
/// Index of the first pose byte after the aligned key.
pub const POSE: usize = ENTRY - size_of::<[f32; 16]>();
/// A view's child vector is a pair of pointers followed by its capacity.
pub const CHILDREN: usize = component_view_cache::proposed::CHILDREN;
/// Only accept the known zone type, without calling a live component virtual.
pub const ZONE: u32 = zone::global::VTABLE.rva;
/// Stable identity carried into the packet instead of the component pointer.
pub const ID: usize = component::RUNTIME_ID.offset;

/// The address sampled for the current view bank.
pub fn view_index() -> Address {
    image::address(VIEW_INDEX)
}

/// The address of the cache's pose-block pointer.
pub fn block_slot(view: Address) -> Address {
    view.offset(BLOCK_OFFSET)
}

/// The generic ship vtable and the five concrete sizes in the engine's lookup order.
pub fn is_ship(vtable: u32) -> bool {
    [
        ship::global::VTABLE.rva,
        ship_extra_small::global::VTABLE.rva,
        ship_small::global::VTABLE.rva,
        ship_medium::global::VTABLE.rva,
        ship_large::global::VTABLE.rva,
        ship_extra_large::global::VTABLE.rva,
    ]
    .contains(&vtable)
}
