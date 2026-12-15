//! The X4 facts this module needs: HoloMap's render-queue preparation (vtable slot 915), its vtable entry, and the
//! camera's movement controller that marks a map menu's camera (as ui_frames reads it).
use x4::data::holo_map;
use x4::facts::Function;

/// U::HoloMap::vfunc915 (9.00 0xe197f0, hotfix 0xe19910): (holomap, camera), void. When holomap+0x2d9 is set it
/// gets or creates the camera's render target and lets its behaviour (+0x2c0) fill one render queue per layer.
/// Pinned by the vtable entry holding it before the swap.
pub static PREPARE: Function = Function::new(0xe197f0, 0, c"", c"holo_map.prepare_render_queues");
/// U::HoloMap's vtable (generated fact holo_map.holomap_vtable).
pub const HOLOMAP_VTABLE: u32 = holo_map::global::HOLOMAP_VTABLE.rva;
/// The preparation's slot in that vtable.
pub const PREPARE_SLOT: usize = 915;
/// camera+0x20: its movement controller (ui_frames' UIF_CONTROLLER).
pub const CAMERA_CONTROLLER: usize = 0x20;
/// U::HoloMapCameraMovementController's vtable, 9.00 RVA (ui_frames' UIF_MAP_CONTROLLER_VT): a map menu's camera.
pub const MAP_CONTROLLER_VT: u32 = 0x2c3fba0;
/// holomap+0x2c0: its behaviour (UniverseMapBehavior, RadarBehavior, ...), read for the per-kind counters.
pub const BEHAVIOR: usize = 0x2c0;
