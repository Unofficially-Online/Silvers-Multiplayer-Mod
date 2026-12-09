//! X4's bytes back at the session end (pilot_native's restore) or after a refused arming: hud_boxes' first.
use x4::{Ordering, patch};

use super::c_api;
use super::pins_verify::{ELAPSED_ENTRY, ICON_ENTRY, RELATION_ENTRY};
use super::state::STATE;
use super::types::PATCH_BYTES;

/// Puts X4's bytes back where ours still stand (getElapsedTime, the relation answer, the icon colour: C's order);
/// unarmed once all three entries are X4's again (pcol_restore).
pub fn restore() {
    c_api::hud_boxes_restore();
    let base = c_api::image_base();
    if STATE.elapsed_installed.is_set()
        && patch::swap_block(
            base,
            ELAPSED_ENTRY,
            &STATE.elapsed_patched.get(),
            &c_api::elapsed_head::<PATCH_BYTES>(),
        )
    {
        STATE.elapsed_installed.set(false);
    }
    if STATE.relation_installed.is_set()
        && patch::swap_block(
            base,
            RELATION_ENTRY,
            &STATE.relation_patched.get(),
            &c_api::relation_head::<PATCH_BYTES>(),
        )
    {
        STATE.relation_installed.set(false);
    }
    if STATE.icon_installed.is_set()
        && patch::swap_block(base, ICON_ENTRY, &STATE.icon_patched.get(), &c_api::icon_head::<PATCH_BYTES>())
    {
        STATE.icon_installed.set(false);
    }
    if !STATE.elapsed_installed.is_set()
        && !STATE.relation_installed.is_set()
        && !STATE.icon_installed.is_set()
    {
        STATE.armed.set(false);
        STATE.hud_ok.swap(0, Ordering::SeqCst);
    }
}
