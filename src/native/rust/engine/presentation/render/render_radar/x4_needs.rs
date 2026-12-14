//! X4 facts for the radar's camera, the holomap and the two view-cache layers.
use x4::data::{
    camera, camera_movement_controller, component, component_view_cache,
    fixed_offset_holo_map_camera_movement_controller as controller, holo_map, image as executable,
    radar_behavior, universe, view_entry_vector,
};
use x4::{Address, image};

/// First address outside the supported image in original build coordinates.
pub const IMAGE_END: u32 = executable::rva::END;
/// Published display view bank.
pub const BANK: u32 = component::global::VIEW_CACHE_LATEST_INDEX.rva;
/// Universe pointer sampled before the camera list.
pub const UNIVERSE: u32 = universe::global::INSTANCE.rva;
/// The player camera is excluded from the radar search.
pub const PLAYER: usize = universe::proposed::PLAYER_CAMERA;
/// Start of the inline camera pointer array.
pub const CAMERAS: usize = universe::CAMERAS;
/// Camera count following the array.
pub const COUNT: usize = universe::proposed::CAMERA_COUNT.offset;
/// Capacity of the inline camera table.
pub const MAX_CAMERAS: usize = (COUNT - CAMERAS) / size_of::<Address>();
/// The camera's movement controller.
pub const CONTROLLER: usize = camera::MOVEMENT_CONTROLLER;
/// The controller that applies a fixed holomap offset.
pub const CONTROLLER_VT: u32 = controller::global::HOLOMAP_CAMERA_CONTROLLER_VTABLE.rva;
/// The controller's map.
pub const MAP: usize = controller::HOLOMAP_CAMERA_CONTROLLER_HOLOMAP;
/// The controller's position and orientation relative to the focus.
pub const OFFSET: usize = controller::HOLOMAP_CAMERA_CONTROLLER_FIXED_OFFSET;
/// The holomap's vtable.
pub const MAP_VT: u32 = holo_map::global::HOLOMAP_VTABLE.rva;
/// The map behavior pointer.
pub const BEHAVIOR: usize = holo_map::HOLOMAP_BEHAVIOR;
/// The radar behavior vtable.
pub const BEHAVIOR_VT: u32 = radar_behavior::global::VTABLE.rva;
/// Runtime ID of the focused ship.
pub const FOCUS: usize = holo_map::HOLOMAP_FOCUS_ID;
/// Origin of the map in its zone.
pub const CENTRE: usize = holo_map::HOLOMAP_CENTRE;
/// The camera's block cache.
pub const BLOCKS: usize = camera::VIEW_BLOCK_CACHE;
/// Saved render eye.
pub const EYE: usize = camera::EYE;
/// The full eye record.
pub const EYE_BYTES: usize = camera::proposed::EYE_BYTES as usize;
/// Runtime ID of a component.
pub const ID: usize = component::RUNTIME_ID.offset;
/// Base of a component's view-cache banks.
pub const CACHE: usize = component::VIEW_CACHE;
/// Bytes in each bank.
pub const STRIDE: usize = component::VIEW_CACHE_STRIDE;
/// The pose block pointer within a bank.
pub const BLOCK: usize = component_view_cache::proposed::POSE_BLOCK;
/// Bytes in a camera entry.
pub const ENTRY: usize = view_entry_vector::proposed::ENTRY_SIZE as usize;
/// The pose occupies the final four float rows after the key and padding.
pub const POSE: usize = ENTRY - size_of::<super::types::RawPose>();

/// The component whose view-cache pointer render_display exchanged.
pub fn component_of(slot: Address, bank: u32) -> Address {
    let offset = BLOCK + CACHE + bank as usize * STRIDE;
    Address::new(slot.value().wrapping_sub(offset))
}

/// The address of an inline camera pointer in the universe's list.
pub fn camera_at(universe: Address, index: usize) -> Address {
    universe.offset(CAMERAS + index * size_of::<Address>())
}

/// The pose in entry i of a bank.
pub fn pose_at(entries: Address, index: usize) -> Address {
    entries.offset(index * ENTRY + POSE)
}

/// The controller transform, camera offset, reference and axis-test function addresses.
pub fn function_rvas() -> [u32; 4] {
    [
        controller::proposed::function::HOLOMAP_CAMERA_CONTROLLER_TRANSFORM.rva,
        camera::proposed::pin::GET_OFFSET_3DC.rva,
        radar_behavior::proposed::function::REFERENCE.rva,
        radar_behavior::proposed::function::AXIS_TEST.rva,
    ]
}

/// Resolve each slot's complete RVA before applying the running build's relocation.
pub fn slots() -> [(u32, u32); 4] {
    let [transform, _, reference, axis_test] = function_rvas();
    [
        (CONTROLLER_VT + camera_movement_controller::slot::APPLY_POSE.offset() as u32, transform),
        (BEHAVIOR_VT + radar_behavior::slot::REFERENCE.offset() as u32, reference),
        (BEHAVIOR_VT + radar_behavior::slot::AXIS_TEST.offset() as u32, axis_test),
        (MAP_VT + component::slot::MOVE.offset() as u32, holo_map::proposed::function::MOVE.rva),
    ]
}

/// Resolve a global at the point the engine samples it.
pub fn global(rva: u32) -> Address {
    image::address(rva)
}
