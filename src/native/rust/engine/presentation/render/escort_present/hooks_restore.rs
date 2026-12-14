//! X4's bytes back at the session end (pilot_native's restore) or after a refused arming.
use x4::data::component;
use x4::patch;

use super::c_api;
use super::pins_verify::MAP_CALLS;
use super::state::STATE;

/// Puts X4's bytes back where ours still stand; the module is unarmed once all three sites are X4's again
/// (esc_restore).
pub fn restore() {
    let base = c_api::image_base();
    if STATE.rel_installed.is_set()
        && patch::swap_block(
            base,
            component::proposed::function::IS_OWN_PROPERTY_FOR_UI.rva,
            &STATE.rel_patched.get(),
            &c_api::rel_entry_bytes(),
        )
    {
        STATE.rel_installed.set(false);
    }
    for (i, site) in MAP_CALLS.into_iter().enumerate() {
        if STATE.map_installed[i].is_set()
            && patch::swap_block(base, site, &STATE.map_patched.get()[i], &STATE.map_original.get()[i])
        {
            STATE.map_installed[i].set(false);
        }
    }
    if !STATE.rel_installed.is_set() && !STATE.map_installed[0].is_set() && !STATE.map_installed[1].is_set() {
        STATE.armed.set(false);
    }
}
