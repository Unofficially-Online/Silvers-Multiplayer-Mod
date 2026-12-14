//! The modes, the near page's layout, the entry's jump and the base pose as the seat anchor writes it.
use core::ffi::c_int;

/// Not armed: X4's copy everywhere (FPCB_OFF).
pub const MODE_OFF: c_int = 0;
/// A seated player's base is its seat (FPCB_ON).
pub const MODE_ON: c_int = 1;
/// Counts the same calls and lets X4's copy through (FPCB_OBSERVE).
pub const MODE_OBSERVE: c_int = 2;
/// The near page's size (pilot_stock_view's PVIEW_PAGE: the pages pslot_alloc_page hands out).
pub const PAGE_BYTES: usize = 4096;
/// Where the entry's stub sits on the page (FPCB_STUB).
pub const STUB: u32 = 0;
/// Where the trampoline sits: X4's first instructions, then the jump back (FPCB_TRAMPOLINE).
pub const TRAMPOLINE: u32 = 64;
/// The length of the entry's `jmp rel32` and of X4's bytes it covers.
pub const PATCH_BYTES: usize = 5;
/// The floats of a base pose (64 bytes: a 4x4 matrix, translation in row 0).
pub const POSE_FLOATS: usize = 16;

/// A base pose on our stack, 16-byte aligned as X4's anchor writes it (C's `aligned(16) float base[16]`).
#[repr(C, align(16))]
pub struct Pose(pub [f32; POSE_FLOATS]);

impl Pose {
    /// Identity's diagonal past row 0 (C's memset 0, then base[4] = base[9] = base[14] = 1.0f).
    pub fn anchor_start() -> Self {
        let mut pose = [0.0f32; POSE_FLOATS];
        pose[4] = 1.0;
        pose[9] = 1.0;
        pose[14] = 1.0;
        Self(pose)
    }
}
