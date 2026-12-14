//! The entry X4's again at the stop.
use x4::patch;

use super::c_api;
use super::drag_set::clear;
use super::state::STATE;

/// The drag cleared and X4's first bytes back where our jump still is (odrag_restore).
pub fn restore() {
    clear();
    if STATE.installed.get() != 0
        && patch::swap_block(
            c_api::image_base(),
            x4::data::order::proposed::function::DEFINITION_LOCATION.rva,
            &STATE.patched.get(),
            &c_api::entry_head(),
        )
    {
        STATE.installed.set(0);
    }
}
