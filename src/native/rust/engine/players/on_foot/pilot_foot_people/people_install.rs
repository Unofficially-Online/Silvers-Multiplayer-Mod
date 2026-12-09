//! Install and restore: on, the stub on its page, then the site's call to it (one 16-byte compare-and-swap); off,
//! X4's five bytes back (the page stays: a thread may be in it).
use x4::data::npc;
use x4::image;
use x4::patch;

use super::c_api;
use super::state::STATE;
use super::stub_write::stub_bytes;

/// The five bytes after the person-click test in NPC::Move.
const SITE: u32 = npc::proposed::site::MOVE_PLAYER_ON_FOOT_TEST_6BC49A.rva;

/// on: the call to the stub when the pin and X4's bytes are as studied; off: X4's bytes back (pfppl_install).
pub fn install(on: bool) {
    let original = c_api::site_original();
    if on && c_api::installed() == 0 {
        let base = c_api::pnat_base();
        if base.is_null()
            || !c_api::pin_holds(&npc::proposed::pin::MOVE_PLAYER_ON_FOOT_TEST)
            || !image::bytes_are_in(base, SITE, &original)
        {
            return;
        }
        if STATE.page.get().is_none() {
            STATE.page.set(c_api::page_alloc());
        }
        let Some(page) = STATE.page.get() else {
            return;
        };
        if !page.write(|code| code.copy(0, &stub_bytes(c_api::cell_address()))) {
            return;
        }
        let stub = page.address_at(0).expect("pfppl_page");
        let patched = patch::call_bytes(patch::rel32(image::address_in(base, SITE), stub));
        STATE.patched.set(patched);
        c_api::set_cell(0);
        c_api::changes_clear();
        if patch::swap_block(base, SITE, &original, &patched) {
            c_api::set_installed(1);
        }
    } else if !on && c_api::installed() != 0 {
        c_api::set_cell(0);
        if patch::swap_block(c_api::pnat_base(), SITE, &STATE.patched.get(), &original) {
            c_api::set_installed(0);
        }
    }
}
