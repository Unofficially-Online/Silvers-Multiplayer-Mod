//! Stand-in offsets within the camera page. The original four use separate ranges.
//! Each further viewpoint has one block containing a manager, shadow universe and camera pair.
use x4::Cell;

use super::types::{CAMERA_SIZE, CAMERAS, CAMERAS2, MANAGER, MANAGER2, PAGE_SIZE, SHADOW, SHADOW2, STANDINS};

/// Start of a stand-in block for the fifth through eighth viewpoints.
const fn block(k: usize) -> u32 {
    0xa000 + (k as u32 - 4) * 0x3000
}

const _: () = assert!(STANDINS == 8 && block(STANDINS) as usize == PAGE_SIZE);
const _: () = assert!(0x1000 + 2 * CAMERA_SIZE == 0x3000);

/// Manager locations by viewpoint, shared with C as rc_k_manager.
pub static MANAGERS: Cell<[u32; STANDINS]> =
    Cell::new([MANAGER as u32, MANAGER2 as u32, 0x300, 0x5000, block(4), block(5), block(6), block(7)]);

/// Universe locations by viewpoint, shared with C as rc_k_shadow.
pub static SHADOWS: Cell<[u32; STANDINS]> = Cell::new([
    SHADOW as u32,
    SHADOW2 as u32,
    0xc00,
    0x5400,
    block(4) + 0x400,
    block(5) + 0x400,
    block(6) + 0x400,
    block(7) + 0x400,
]);

/// First camera in each double buffer, shared with C as rc_k_cameras.
pub static PAIRS: Cell<[u32; STANDINS]> = Cell::new([
    CAMERAS as u32,
    CAMERAS2 as u32,
    0x6000,
    0x8000,
    block(4) + 0x1000,
    block(5) + 0x1000,
    block(6) + 0x1000,
    block(7) + 0x1000,
]);

/// Offset of the manager for a latched viewpoint.
pub fn k_manager(k: u32) -> u32 {
    MANAGERS.at(k as usize)
}

/// Offset of the shadow universe for a latched viewpoint.
pub fn k_shadow(k: u32) -> u32 {
    SHADOWS.at(k as usize)
}

/// Offset of the camera pair for a latched viewpoint.
pub fn k_cameras(k: u32) -> u32 {
    PAIRS.at(k as usize)
}
