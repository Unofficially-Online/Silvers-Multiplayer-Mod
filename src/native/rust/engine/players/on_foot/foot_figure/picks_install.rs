//! Installing the picks' stubs: all four or none, and never silently (a refusal names its reason and site).
use x4::image;
use x4::patch::{self, CodeWriter};

use super::c_api;
use super::figure_arm::refuse;
use super::figure_find::own_component;
use super::pins_verify::picks_pinned;
use super::state::STATE;
use super::stub_write::{store_form, stub_bytes};
use super::types::{PAGE_BYTES, PICK_SITES, PICK_STUB, PICKS, STORE_BYTES};

/// The page's bytes: int3 over the four stubs' room, then each site's stub (C's writes between the protections).
fn stubs_write(code: &mut CodeWriter<PAGE_BYTES>, stores: &[[u8; STORE_BYTES]; PICK_SITES]) -> bool {
    let base = c_api::pnat_base();
    let mut ok = code.fill_int3(0, PICK_SITES as u32 * PICK_STUB);
    for (i, (pick, store)) in PICKS.iter().zip(stores).enumerate() {
        let back = image::address_in(base, pick.store.rva).offset(STORE_BYTES);
        let (bytes, n) = stub_bytes(store, back);
        ok &= code.copy(PICK_STUB * i as u32, &bytes[..n]);
    }
    ok
}

/// The four stores jump to their stubs; a refused one takes the earlier ones back (ffig_picks_install).
pub fn picks_install() -> bool {
    if STATE.picks_installed.is_set() {
        return true;
    }
    let base = c_api::pnat_base();
    if base.is_null() {
        return refuse(c"pick_base", 0);
    }
    if !picks_pinned() {
        return false;
    }
    if STATE.page.get().is_null() {
        STATE.page.set(c_api::alloc_page());
    }
    let Some(page) = c_api::figure_page() else {
        return refuse(c"pick_page", 0);
    };
    for (i, pick) in PICKS.iter().enumerate() {
        let mut stores = STATE.pick_store.get();
        stores[i] = image::bytes_in::<STORE_BYTES>(base, pick.store.rva);
        STATE.pick_store.set(stores);
        if !store_form(pick.store.rva, &stores[i]) {
            return refuse(c"pick_store_form", pick.store.rva);
        }
    }
    let stores = STATE.pick_store.get();
    if !page.write(|code| stubs_write(code, &stores)) {
        return refuse(c"pick_page_protect", 0);
    }
    STATE.pick_cell.set(own_component());
    for (i, pick) in PICKS.iter().enumerate() {
        let at = pick.store.rva;
        let stub = page.address_at(PICK_STUB * i as u32).expect("ffig_page");
        let mut patched = STATE.pick_patched.get();
        patched[i] = patch::jump_bytes(patch::rel32(image::address_in(base, at), stub));
        STATE.pick_patched.set(patched);
        if !c_api::patch(at, &stores[i], &patched[i]) {
            let mut back = true;
            for (j, earlier) in PICKS.iter().enumerate().take(i).rev() {
                back &= c_api::patch(earlier.store.rva, &patched[j], &stores[j]);
            }
            STATE.pick_cell.set(x4::Address::NULL);
            return refuse(if back { c"pick_cas" } else { c"pick_cas_unrolled" }, at);
        }
    }
    STATE.picks_installed.set(true);
    true
}
