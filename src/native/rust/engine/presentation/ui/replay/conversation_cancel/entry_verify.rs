//! The per-tick check: the entry still jumps to our stub.
use x4::image;

use super::c_api;
use super::state::STATE;

/// True while the entry is ours, or nothing is installed (cvc_intact; C's plain memcmp of five bytes).
pub fn verify_intact() -> bool {
    STATE.installed.get() == 0
        || image::bytes_are_in(c_api::image_base(), c_api::entry_rva(), &STATE.patched.get())
}
