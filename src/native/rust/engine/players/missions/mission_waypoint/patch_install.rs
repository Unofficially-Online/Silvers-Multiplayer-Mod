//! The property's call re-pointed at a page near it, and back (C's amw_pins, amw_alloc_page, amw_install,
//! amw_restore).
use x4::patch::{self, Stub};
use x4::require::pin_ok;
use x4::{Address, CText, Ordering, image};

use super::c_api;
use super::state::STATE;
use super::types::{CALL, CALL_BYTES, PAGE, PINS, RECORD_FN, SITE};

/// The site's call in the running image.
fn site() -> Address {
    image::address(SITE.rva)
}

/// X4's code as pinned, and the site still calls the record reader.
pub fn pins() -> bool {
    if image::base().is_null() || !PINS.into_iter().all(pin_ok) {
        return false;
    }
    let mut call = [0u8; CALL_BYTES];
    if !site().read_into(&mut call) || call[0] != CALL {
        return false;
    }
    let rel = i32::from_le_bytes([call[1], call[2], call[3], call[4]]);
    i64::from(rel) == patch::rel32(site(), image::address(RECORD_FN.rva))
}

/// A page within half a 32-bit call's reach of the site (64 KiB steps outward, below first) holding the
/// jump to the record function.
fn page_near() -> Option<Stub<PAGE>> {
    // DECLARED DEVIATION: the page holds `jmp [rip+0]; dq amw_record` (x4's stub) where C wrote
    // `mov rax, amw_record; jmp rax`: the same target, rax not clobbered.
    let site_at = site().value() as i64;
    Stub::near(SITE, c_api::record_entry(), |code| {
        let d = code.address().value() as i64 - site_at;
        d > i64::from(i32::MIN / 2) && d < i64::from(i32::MAX / 2)
    })
}

/// Points the property's call at the page; true when the call is ours, else false and `why`.
pub fn install() -> bool {
    if STATE.installed.get() != 0 {
        return true;
    }
    if !pins() {
        STATE.why.set(CText::of(c"pins"));
        return false;
    }
    if STATE.page.get().is_none() {
        STATE.page.set(page_near());
    }
    let Some(page) = STATE.page.get() else {
        STATE.why.set(CText::of(c"page"));
        return false;
    };
    let mut original = [0u8; CALL_BYTES];
    if !site().read_into(&mut original) {
        STATE.why.set(CText::of(c"site"));
        return false;
    }
    let patched = patch::call_bytes(patch::rel32(site(), page.code().address()));
    STATE.original_call.set(original);
    STATE.patched.set(patched);
    STATE.id.fill(0);
    STATE.mission.fill(0);
    STATE.known.fill(0);
    let counts = &STATE.counts;
    for counter in [&counts.answered, &counts.native, &counts.none, &counts.refreshes, &counts.refused] {
        counter.store(0, Ordering::SeqCst);
    }
    if !c_api::swap_bytes(SITE.rva, &original, &patched) {
        STATE.why.set(CText::of(c"site"));
        return false;
    }
    STATE.installed.set(1);
    STATE.why.set(CText::of(c"-"));
    true
}

/// X4's call back at the session's end; `why` says "restore" when the bytes were not ours any more.
pub fn restore() {
    if STATE.installed.get() == 0 {
        return;
    }
    if c_api::swap_bytes(SITE.rva, &STATE.patched.get(), &STATE.original_call.get()) {
        STATE.installed.set(0);
        STATE.why.set(CText::of(c"off"));
    } else {
        STATE.why.set(CText::of(c"restore"));
    }
}
