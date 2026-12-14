//! Our near page with four stubs (the owner hook, then one per use) and the ten sites' writes, plain protected
//! writes as the C makes them; the uninstall puts the owner questions back first. Frame thread, no call in them.
use x4::data::production_module as module;
use x4::patch::{self, CodePage};
use x4::{CText, image};

use super::c_api;
use super::sites_verify::pins;
use super::state::STATE;
use super::types::{OWNER_CALL_BYTES, PAGE_BYTES, SITES, STUB_BYTES, USE_CALL_BYTES, USES};

/// `nop`, the owner question's sixth byte after our 5-byte call.
const NOP: u8 = 0x90;

/// One write of a site's bytes (rsch_write: protect, copy, protection back, flush).
fn write_site(rva: u32, bytes: &[u8]) -> bool {
    patch::write_code(image::address(rva), bytes)
}

/// Our sites go back, the owner questions first: a use without its question only passes on (rsch_uninstall).
pub fn uninstall() -> bool {
    let mut ok = true;
    if !STATE.installed.is_set() {
        return true;
    }
    for (i, site) in SITES.iter().enumerate() {
        if owner_holds_patched(i, site.owner) && !write_site(site.owner, &STATE.owner_original.at(i)) {
            ok = false;
        }
    }
    for (i, site) in SITES.iter().enumerate() {
        if owner_holds_patched(i, site.owner) {
            ok = false;
        }
    }
    if !ok {
        return false;
    }
    STATE.pending.set(0);
    for (i, site) in SITES.iter().enumerate() {
        let holds =
            image::address(site.using).load_plain::<[u8; USE_CALL_BYTES]>() == STATE.use_patched.at(i);
        if holds && !write_site(site.using, &STATE.use_original.at(i)) {
            ok = false;
        }
    }
    if ok {
        STATE.installed.set(false);
    }
    ok
}

/// Owner question i holds our call (C's plain memcmp of X4's code).
fn owner_holds_patched(i: usize, rva: u32) -> bool {
    image::address(rva).load_plain::<[u8; OWNER_CALL_BYTES]>() == STATE.owner_patched.at(i)
}

/// Our page near the regions, found once and kept (C's search from the region's 64 KiB boundary).
fn page() -> Option<CodePage<PAGE_BYTES>> {
    if let Some(page) = STATE.page.get() {
        return Some(page);
    }
    let page =
        CodePage::<PAGE_BYTES>::near(module::proposed::pin::STEP_OWNER_QUESTIONS, c_api::page_in_reach)?;
    STATE.page.set(Some(page));
    Some(page)
}

/// The stub page, then the sites; the uses first (rsch_install). On the frame thread, which runs the simulation.
pub fn install() -> bool {
    if STATE.installed.is_set() {
        return true;
    }
    if x4::os::thread_id() != c_api::ui_thread() {
        STATE.why.set(CText::of(c"thread"));
        return false;
    }
    if !pins() {
        STATE.why.set(CText::of(c"pins"));
        return false;
    }
    let Some(page) = page() else {
        STATE.why.set(CText::of(c"page"));
        return false;
    };
    let hooks = [c_api::post_code(), c_api::knows_code(), c_api::add_code()];
    let written = page.write(|code| {
        let mut ok = code.fill_int3(0, (1 + USES) * STUB_BYTES) && code.jump(0, c_api::owner_code());
        for (u, hook) in (1u32..).zip(hooks) {
            ok = ok && code.jump(u * STUB_BYTES, hook);
        }
        ok
    });
    if !written {
        STATE.why.set(CText::of(c"page_protect"));
        return false;
    }
    let owner_stub = page.address_at(0).expect("owner stub");
    for (i, site) in SITES.iter().enumerate() {
        let use_stub = page.address_at((1 + site.kind) * STUB_BYTES).expect("use stub");
        let owner_rel = patch::rel32(image::address(site.owner), owner_stub);
        let use_rel = patch::rel32(image::address(site.using), use_stub);
        STATE.owner_original.set_at(i, image::address(site.owner).load_plain::<[u8; OWNER_CALL_BYTES]>());
        STATE.use_original.set_at(i, image::address(site.using).load_plain::<[u8; USE_CALL_BYTES]>());
        let call = patch::call_bytes(owner_rel);
        STATE.owner_patched.set_at(i, [call[0], call[1], call[2], call[3], call[4], NOP]);
        STATE.use_patched.set_at(i, patch::call_bytes(use_rel));
    }
    // Use sites first: with only an owner question in, a slot's module reaches X4's call with X4's player.
    STATE.installed.set(true);
    for (i, site) in SITES.iter().enumerate() {
        if !write_site(site.using, &STATE.use_patched.at(i)) {
            STATE.why.set(CText::of(c"site_write"));
            let _ = uninstall();
            return false;
        }
    }
    for (i, site) in SITES.iter().enumerate() {
        if !write_site(site.owner, &STATE.owner_patched.at(i)) {
            STATE.why.set(CText::of(c"site_write"));
            let _ = uninstall();
            return false;
        }
    }
    true
}
