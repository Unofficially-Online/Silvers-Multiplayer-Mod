//! The site: X4's call of its player's soft target in the weapon-mode update, re-pointed (by CAS of its block) at a
//! trampoline on a page near it that hands the turret to the rule; the pins, arming before the first frame, the
//! tick's check and the stop's uninstall.
use x4::CText;
use x4::data::{player, turret_manager, universe_id_map};
use x4::patch::{self, CodePage};
use x4::{image, pin_ok};

use super::c_api;
use super::state::STATE;
use super::types::{PAGE_BYTES, REACH_MARGIN, SITE_BYTES, TRAMPOLINE_HEAD, TRAMPOLINE_ROOM};

/// The call's site (TAST_SITE).
const SITE: &x4::facts::Site = &turret_manager::proposed::site::UPDATE_PLAYER_TARGET_CALL;

/// X4's call at the site: `call` its player's soft-target getter (tast_original).
pub fn original_bytes() -> [u8; SITE_BYTES] {
    patch::call_bytes(patch::rel32(image::address(SITE.rva), player::proposed::function::SOFT_TARGET.entry()))
}

/// The pinned block, the getter and the call as X4 has it; then X4's two functions for the rule (tast_pins).
fn pins() -> bool {
    for pin in [&turret_manager::proposed::pin::UPDATE_TARGET_BLOCK, &player::proposed::function::SOFT_TARGET]
    {
        if !pin_ok(pin) {
            c_api::set_pin_failed(pin.rva);
            return false;
        }
    }
    let mut now = [0u8; SITE_BYTES];
    if !image::address(SITE.rva).read_into(&mut now) || now != original_bytes() {
        c_api::set_pin_failed(SITE.rva);
        return false;
    }
    c_api::set_functions(
        player::proposed::function::SOFT_TARGET.entry(),
        universe_id_map::function::FIND.entry(),
    );
    true
}

/// A page near the site within reach of its rel32 (C's search: 64 KiB steps, below first) (tast_alloc_page).
fn find_page() -> Option<CodePage<PAGE_BYTES>> {
    let end = image::address(SITE.rva).offset(SITE_BYTES).value() as i64;
    CodePage::<PAGE_BYTES>::near(SITE, |page| {
        let d = page.address_at(0).map_or(0, |at| at.value() as i64).wrapping_sub(end);
        d > i64::from(i32::MIN) + REACH_MARGIN && d < i64::from(i32::MAX) - REACH_MARGIN
    })
}

/// The trampoline and the site (CAS of the call); false refused, nothing written (tast_install).
pub fn install() -> bool {
    if STATE.installed.get() != 0 {
        return true;
    }
    if c_api::page().is_none()
        && let Some(found) = find_page()
    {
        c_api::set_page(found);
    }
    let Some(page) = c_api::page() else {
        STATE.why.set(CText::of(c"page"));
        return false;
    };
    let mut trampoline = [0u8; TRAMPOLINE_HEAD.len() + 8];
    trampoline[..TRAMPOLINE_HEAD.len()].copy_from_slice(&TRAMPOLINE_HEAD);
    trampoline[TRAMPOLINE_HEAD.len()..].copy_from_slice(&(c_api::rule_code().value() as u64).to_le_bytes());
    if !page.write(|code| code.fill_int3(0, TRAMPOLINE_ROOM) && code.copy(0, &trampoline)) {
        STATE.why.set(CText::of(c"page"));
        return false;
    }
    let original = original_bytes();
    let to = page.address_at(0).expect("the page's start");
    STATE.patched.set(patch::call_bytes(patch::rel32(image::address(SITE.rva), to)));
    STATE.installed.set(1); // before the site: an update that reaches it already answers
    if !c_api::swap_site(SITE.rva, &original, &STATE.patched.get()) {
        STATE.installed.set(0);
        STATE.why.set(CText::of(c"site"));
        return false;
    }
    true
}

/// At the stop: the call back by CAS (tast_uninstall).
pub fn uninstall() {
    if STATE.installed.get() == 0 {
        return;
    }
    STATE.installed.set(0); // the rule answers X4's from here on
    if !c_api::swap_site(SITE.rva, &STATE.patched.get(), &original_bytes()) {
        STATE.why.set(CText::of(c"restore"));
    }
}

/// Every gate tick: false when the site is not ours any more (tast_check).
pub fn check() -> bool {
    if STATE.installed.get() == 0 {
        return true;
    }
    let mut now = [0u8; SITE_BYTES];
    if image::address(SITE.rva).read_into(&mut now) && now == STATE.patched.get() {
        return true;
    }
    if STATE.check_why.get().is(c"-") {
        STATE.check_why.set(CText::of(c"site_lost"));
    }
    false
}

/// gate.turret_assist(): before the snapshot load and the first admitted frame, on the UI thread (tast_arm).
pub fn arm() -> bool {
    if STATE.installed.get() != 0 {
        return x4::gate::active();
    }
    if !x4::gate::active()
        || x4::gate::boot_mode() == 0
        || x4::gate::boot_phase() != 0
        || c_api::issued() != 0
        || !x4::gate::on_frame_thread()
    {
        STATE.why.set(CText::of(c"late"));
        return false;
    }
    if !pins() {
        STATE.why.set(CText::of(c"pins"));
        return false;
    }
    if !install() {
        return false;
    }
    STATE.armed.set(1);
    true
}
