//! Pilot eye's numbers: X4's (from the facts) and its own limits; the pose as X4 keeps it.
use x4::data::{
    camera, camera_movement_controller as link, component, first_person_controller as fpc, positional,
};

/// A PosRot as X4 keeps it: the translation, then three rows (row vectors), four floats each.
pub type Pose = [f32; 16];

/// A pose on our stack that X4 writes (C's `aligned(16) float local[16]`: X4's SSE code stores it aligned).
#[repr(C, align(16))]
#[derive(Clone, Copy)]
pub struct Block(pub Pose);

/// The slots of X4's first-person controller vtable the copy takes (PEYE_FPC_SLOTS).
pub const FPC_SLOTS: usize = fpc::proposed::VTABLE_SLOT_COUNT as usize;
/// The copy's length: the column object, then the slots (1 + PEYE_FPC_SLOTS).
pub const VT_LENGTH: usize = 50;
/// The controller's pose slot (PEYE_POSE_SLOT): (this, out PosRot, time, overwrite).
pub const POSE_SLOT: usize = link::proposed::slot::POSE.0 as usize;
/// A component's movement controller (PEYE_MOVEMENT).
pub const MOVEMENT: usize = positional::MOVEMENT_CONTROLLER;
/// A view cache bank's published local PosRot, NULL = the identity (PEYE_VIEW_BLOCK).
pub const VIEW_BLOCK: usize = component::VIEW0_POSE - component::VIEW_CACHE;
/// The camera's anchor scene: the component its anchor is on (PEYE_CAMERA_ANCHOR).
pub const CAMERA_ANCHOR: usize = camera::proposed::ANCHOR_SCENE;
/// Metres: a smaller D translation is the same seat (PEYE_SAME_TRANSLATION).
pub const SAME_TRANSLATION: f64 = 1e-4;
/// A smaller D rotation difference is the same seat (PEYE_SAME_ROTATION).
pub const SAME_ROTATION: f64 = 1e-5;
/// A seat's rows must be orthonormal to this (PEYE_RIGID).
pub const RIGID: f64 = 1e-3;

const _: () = assert!(VT_LENGTH == 1 + FPC_SLOTS);
