//! The arm, before the first tick on the UI thread: the pins, the page with the stubs, every site switched to
//! ours, all or none (C: tsig_arm).
use x4::data::component_view_cache::global::LOCK;
use x4::{Address, CText, Ordering, gate, image, os};

use super::c_api;
use super::site_install::switch;
use super::sites_verify::site_ok;
use super::state::STATE;
use super::stubs_write::stub_bytes;
use super::types::{CALL, CALL_HEAD, PAGE, SET_EVENT, SIGNALLED, SITES, SLOTS, SPARED, STRIDE};

/// "kernel32.dll" in UTF-16 with its terminating 0.
const KERNEL32: [u16; 13] = {
    let name = b"kernel32.dll\0";
    let mut wide = [0u16; 13];
    let mut i = 0;
    while i < wide.len() {
        wide[i] = name[i] as u16;
        i += 1;
    }
    wide
};

/// Refused at `why`: the stage named; false.
fn refuse(why: &'static core::ffi::CStr) -> bool {
    STATE.stage.set(CText::of(why));
    false
}

/// A page is near enough: every site and the view lock within a rel32 (64 KiB to spare).
fn reaches(page: usize) -> bool {
    let near = |at: usize| {
        let d = (page as isize).wrapping_sub(at as isize) as i64;
        d > i64::from(i32::MIN) + 0x10000 && d < i64::from(i32::MAX) - 0x10000
    };
    let mut reachable = true;
    for i in 0..SITES {
        if !near(image::address(c_api::site_rva(i)).value()) {
            reachable = false;
        }
    }
    reachable && near(image::address(LOCK.rva).value())
}

/// Arm: 1 armed (or armed already), 0 refused (the stage says why; nothing left changed unless "busy" left a site
/// that would not go back).
pub fn arm() -> bool {
    if STATE.installed.is_set() {
        return true;
    }
    if !gate::active() || image::base().is_null() || os::thread_id() != c_api::ui_thread() {
        return refuse(c"state");
    }
    let test = STATE.set_event_test.get();
    let set_event =
        if test.is_null() { os::export(&KERNEL32, c"SetEvent").unwrap_or(Address::NULL) } else { test };
    for i in 0..SITES {
        if set_event.is_null() || !site_ok(i, set_event) {
            c_api::set_pin_failed_rva(c_api::site_rva(i));
            return refuse(c"pins");
        }
    }
    if STATE.page.get().is_null() {
        STATE.page.set(c_api::alloc_page_near(image::address(c_api::site_rva(0)), reaches));
        if STATE.page.get().is_null() {
            return refuse(c"page");
        }
    }
    let page = STATE.page.get();
    let live = page.offset(PAGE);
    STATE.live.set(live);
    let written = c_api::write_page(page, |w| {
        live.offset(SET_EVENT).store_plain::<usize>(set_event.value());
        live.offset(SIGNALLED).store_plain::<u64>(0);
        live.offset(SPARED).store_plain::<u64>(0);
        for i in 0..SITES {
            let start = page.offset(STRIDE * i);
            if !w.copy((STRIDE * i) as u32, &stub_bytes(c_api::site_lock(i), start.value(), live.value())) {
                return false;
            }
            live.offset(SLOTS + 8 * i).store_plain::<usize>(start.value());
        }
        true
    });
    if !written {
        return refuse(c"page");
    }
    record_sites(live);
    STATE.failures.set(0);
    STATE.restored.set(false);
    STATE.any.swap(1, Ordering::SeqCst);
    switch_all()
}

/// Each site's bytes as X4 has them and as ours: call [its slot].
fn record_sites(live: Address) {
    let (mut original, mut patched) = (STATE.original.get(), STATE.patched.get());
    for i in 0..SITES {
        let rva = c_api::site_rva(i);
        let at = image::address(rva);
        let slot = live.offset(SLOTS + 8 * i).value();
        let d = slot.wrapping_sub(at.value() + CALL) as i32;
        original[i] = image::bytes_in::<CALL>(Address::new(image::base() as usize), rva);
        patched[i][..2].copy_from_slice(&CALL_HEAD);
        patched[i][2..].copy_from_slice(&d.to_le_bytes());
    }
    STATE.original.set(original);
    STATE.patched.set(patched);
}

/// Every site to ours; on a refusal the switched ones back (last first) and "busy".
fn switch_all() -> bool {
    let (original, patched) = (STATE.original.get(), STATE.patched.get());
    for i in 0..SITES {
        if !switch(i, &original[i], &patched[i]) {
            for k in (0..i).rev() {
                switch(k, &patched[k], &original[k]);
            }
            let left = (0..SITES).any(|k| !image::bytes_are(c_api::site_rva(k), &original[k]));
            if !left {
                STATE.any.swap(0, Ordering::SeqCst);
            }
            return refuse(c"busy");
        }
    }
    STATE.installed.set(true);
    STATE.intact.set(true);
    STATE.stage.set(CText::of(c"armed"));
    true
}
