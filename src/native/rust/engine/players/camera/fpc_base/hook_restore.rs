//! X4's bytes back at the stop: the UI camera's part first, then the entry; the module off.
use x4::patch;

use super::c_api;
use super::pins_verify::COPY_ENTRY;
use super::state::STATE;
use super::types::{MODE_OFF, PATCH_BYTES};

/// The UI part restored, the seat flag cleared, the entry's five bytes back where ours still stand, off
/// (fpcb_restore).
pub fn restore() {
    c_api::ui_restore();
    c_api::at_seat_set(0);
    if STATE.installed.is_set()
        && patch::swap_block(
            c_api::image_base(),
            COPY_ENTRY,
            &STATE.patched.get(),
            &c_api::head::<PATCH_BYTES>(),
        )
    {
        STATE.installed.set(false);
    }
    STATE.mode.set(MODE_OFF);
}
