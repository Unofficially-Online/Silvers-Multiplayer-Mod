//! The page's camera slots (C's rc_manager_camera, rc_shadow_player, rc_shadow_camera, rc_manager2_camera,
//! rc_k_manager_camera): where our page mirrors X4's cutscene manager camera and universe player / camera for each
//! stand-in. The frame and the check write them; the stubs read them through `standin`.
use x4::Address;

use super::c_api::{k_manager, page};
use super::types::{CAMERA_IN_MANAGER, CAMERA_IN_UNIVERSE, MANAGER, MANAGER2, PLAYER_IN_UNIVERSE, SHADOW};

/// Stand-in 0's manager camera slot.
pub fn manager_camera() -> Address {
    page().offset(MANAGER + CAMERA_IN_MANAGER)
}

/// Stand-in 0's shadow universe player slot (the view point).
pub fn shadow_player() -> Address {
    page().offset(SHADOW + PLAYER_IN_UNIVERSE)
}

/// Stand-in 0's shadow universe camera slot.
pub fn shadow_camera() -> Address {
    page().offset(SHADOW + CAMERA_IN_UNIVERSE)
}

/// Stand-in 1's (view point 2's) manager camera slot.
pub fn manager2_camera() -> Address {
    page().offset(MANAGER2 + CAMERA_IN_MANAGER)
}

/// Stand-in k's manager camera slot (k below the stand-in count, as C indexes its table unchecked).
pub fn k_manager_camera(k: u32) -> Address {
    page().offset(k_manager(k) as usize + CAMERA_IN_MANAGER)
}
