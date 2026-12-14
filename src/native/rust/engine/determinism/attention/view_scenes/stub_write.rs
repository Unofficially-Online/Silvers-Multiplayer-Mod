//! The walking update's read of scene A, put right: the bytes of the stub region_camera places at that read (C's
//! vsc_fpc_frame_stub_bytes). The stub reads the scene of the FPC's character (rsi), A when it has none, and
//! jumps back to `resume`; no call, no stack.
use x4::data::physics_scene;
use x4::image;

use super::c_api::{FRAME_STUB_HEAD, FRAME_STUB_LOAD};
use super::types::FRAME_STUB_BYTES;

/// Write the stub into `out` (region_camera's page): head, A's address, the load and jump, `resume`; the length.
pub fn frame_stub_write(out: &mut [u8], resume: u64) -> usize {
    let a = image::address(physics_scene::global::MAIN.rva).value() as u64;
    let mut n = 0;
    for part in [&FRAME_STUB_HEAD[..], &a.to_le_bytes(), &FRAME_STUB_LOAD, &resume.to_le_bytes()] {
        out[n..n + part.len()].copy_from_slice(part);
        n += part.len();
    }
    debug_assert_eq!(n, FRAME_STUB_BYTES);
    n
}
