//! The replay's every pass: our jumps still in every entry we patched.
use x4::image;

use super::c_api;
use super::pins_verify::verify_bytes;
use super::state::STATE;
use super::types::JUMP_BYTES;

/// Installed, the region made, and every entry we patched still holds our jump (uiguard_intact).
pub fn verify_intact() -> bool {
    if STATE.installed.get() == 0 || c_api::region().is_null() {
        return false;
    }
    let base = c_api::image_base();
    for i in 0..c_api::guard_count() {
        if STATE.on.at(i as usize) != 0
            && !verify_bytes(
                image::address_in(base, c_api::entry_rva(i)),
                c_api::patched_bytes(i),
                JUMP_BYTES,
            )
        {
            return false;
        }
    }
    true
}
