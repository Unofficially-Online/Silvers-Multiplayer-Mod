//! The four sites re-pointed at their stubs once, all or none, and back for the tests (C's pgone_alloc_near,
//! pgone_write_stubs, pgone_remove, pgone_install).
use x4::patch::CodePage;
use x4::{CText, image};

use super::c_api;
use super::site_read::{rel_to, site, site_state, stub};
use super::site_swap::swap;
use super::state::STATE;
use super::types::{CALL_BYTES, HandFn, PAGE, SITES, STUB, SiteState};

/// X4's hand-over in the running image.
fn hand_over() -> x4::Address {
    image::address(x4::data::player::proposed::function::HAND_OBJECTS.rva)
}

/// A page every call reaches whole: searched outward from site 0 (64 KiB steps up to 0x70000000, below
/// first).
fn page_near() -> Option<CodePage<PAGE>> {
    CodePage::near(SITES[0], |page| {
        let start = page.address_at(0).map_or(0, |at| at.value()) as i64;
        (0..SITES.len()).all(|i| {
            let end = site(i).value() as i64 + CALL_BYTES as i64;
            start - end >= i64::from(i32::MIN) && start + PAGE as i64 - end <= i64::from(i32::MAX)
        })
    })
}

/// Every stub: `jmp [rip+0]; dq pgone_call` (one write session of the page).
fn write_stubs(page: CodePage<PAGE>) -> bool {
    // DECLARED DEVIATION: when the page's protection back to execute-read is refused, the page is not flushed
    // (C flushed it anyway; nothing ran from it).
    let entry = c_api::call_entry();
    page.write(|writer| (0..SITES.len() as u32).all(|i| writer.jump(STUB * i, entry)))
}

/// Back to X4's calls; a site no longer ours stays as it is (then false, still installed). Tests only.
pub fn remove() -> bool {
    let mut all = true;
    for i in 0..SITES.len() {
        let state = site_state(i);
        if state == SiteState::Other
            || (state == SiteState::Ours && !swap(i, rel_to(i, stub(i)), rel_to(i, hand_over())))
        {
            all = false;
        }
    }
    if all {
        STATE.installed.set(0);
        STATE.stage.set(CText::of(c"removed"));
    }
    all
}

/// Once, from the crash note's arming: every site X4's call, the page (made once), the stubs, then the four
/// swaps; a refused swap takes the others back. True when installed (also when it already was).
pub fn install() -> bool {
    if STATE.installed.get() != 0 {
        return true;
    }
    if image::base().is_null() {
        STATE.stage.set(CText::of(c"image"));
        return false;
    }
    if (0..SITES.len()).any(|i| site_state(i) != SiteState::X4s) {
        STATE.stage.set(CText::of(c"site"));
        return false;
    }
    if STATE.stubs.get().is_none() {
        STATE.stubs.set(page_near());
    }
    let Some(page) = STATE.stubs.get() else {
        STATE.stage.set(CText::of(c"page"));
        return false;
    };
    STATE.original.set(hand_over().as_c_fn::<HandFn>());
    if !write_stubs(page) {
        STATE.stage.set(CText::of(c"stubs"));
        return false;
    }
    for i in 0..SITES.len() {
        if !swap(i, rel_to(i, hand_over()), rel_to(i, stub(i))) {
            remove();
            STATE.stage.set(CText::of(c"cas"));
            return false;
        }
    }
    STATE.installed.set(1);
    STATE.stage.set(CText::of(c"installed"));
    true
}
