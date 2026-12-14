//! The wait site (C's site.h): X4's main loop calls WaitForSingleObject through `call [rip+disp32]`; installing
//! points that displacement at our page, whose first 8 bytes hold the kept C rmid_wait. Install (main thread, gate
//! tick, once the render-only frames are ready), the tick's check, and the restore at the stop.
use x4::{Address, CText, Ordering, image, patch};

use super::c_api;
use super::presents_note::fail;
use super::state::STATE;
use super::types::{IDLE, PAGE_READONLY, TIMER_HIGH_RESOLUTION, WAIT_IAT, WAIT_SITE};

/// The call instruction's length (ff 15 disp32).
const CALL_BYTES: u32 = 6;
/// The page C allocates near the site.
const PAGE_BYTES: usize = 4096;
/// The room C keeps from either end of the displacement's range.
const DISP_ROOM: i64 = 0x10000;

/// C's rmid_disp_to: the displacement the call at the site needs to reach `target`.
pub fn disp_to(target: *const u8) -> i32 {
    patch::disp_to(WAIT_SITE, CALL_BYTES, target)
}

/// C's rmid_disp_fits: `target` is within the displacement's range with 64 KiB to spare at each end.
fn disp_fits(target: *const u8) -> bool {
    let d = (target as isize as i64)
        .wrapping_sub(image::p(WAIT_SITE).wrapping_add(CALL_BYTES as usize) as isize as i64);
    d > i64::from(i32::MIN) + DISP_ROOM && d < i64::from(i32::MAX) - DISP_ROOM
}

/// C's rmid_site_state: 0 the original (the import slot), 1 ours (the page), -1 anything else or unreadable.
pub fn site_state() -> i32 {
    let mut now = [0u8; CALL_BYTES as usize];
    if c_api::site_read(now.as_mut_ptr()) == 0 || now[0] != 0xff || now[1] != 0x15 {
        return -1;
    }
    let d = i32::from_le_bytes([now[2], now[3], now[4], now[5]]);
    if d == disp_to(image::p(WAIT_IAT)) {
        return 0;
    }
    let page = STATE.page.get();
    if !page.is_null() && d == disp_to(page.as_c()) {
        return 1;
    }
    -1
}

/// C's rmid_site_swap: the displacement from `expected` to `value` in one 16-byte CAS of the aligned block holding
/// it (protection raised and back, the block's instruction cache flushed).
pub fn site_swap(expected: i32, value: i32) -> bool {
    patch::swap_block(
        Address::new(image::base() as usize),
        WAIT_SITE + 2,
        &expected.to_le_bytes(),
        &value.to_le_bytes(),
    )
}

/// C's rmid_alloc_page: a read-write page within the displacement's range of the site (nearest first, below
/// before above, in 64 KiB steps); null when none.
fn alloc_page() -> *mut u8 {
    patch::alloc_near(image::p(WAIT_SITE), PAGE_BYTES, |p: *mut u8| disp_fits(p.cast_const()))
}

/// C's rmid_install: the pins, the site unchanged, the events, the timer, the page pointing at rmid_wait, then the
/// site swapped. True when installed (or already); a failure is noted (rmid_fail) and false.
pub fn install() -> bool {
    if c_api::installed() != 0 {
        return true;
    }
    if STATE.failed.get() != 0 {
        return false;
    }
    if x4::os::thread_id() != c_api::main_thread() {
        return false;
    }
    if c_api::pins() == 0 {
        let why = STATE.why.get();
        return fail(if why.is(c"-") { CText::of(c"pins") } else { why });
    }
    if site_state() != 0 {
        return fail(CText::of(c"site"));
    }
    if STATE.ready_event.get().is_null() {
        STATE.ready_event.set(c_api::event_new());
        if STATE.ready_event.get().is_null() {
            return fail(CText::of(c"event"));
        }
    }
    if STATE.flipped_event.get().is_null() {
        STATE.flipped_event.set(c_api::event_new());
        if STATE.flipped_event.get().is_null() {
            return fail(CText::of(c"event"));
        }
    }
    if STATE.timer.get().is_null() {
        // a high-resolution waitable timer, else an ordinary one, else millisecond waits
        STATE.timer.set(c_api::timer_new(TIMER_HIGH_RESOLUTION));
        if STATE.timer.get().is_null() {
            STATE.timer.set(c_api::timer_new(0));
        }
    }
    if STATE.page.get().is_null() {
        STATE.page.set(Address::new(alloc_page() as usize));
        if STATE.page.get().is_null() {
            return fail(CText::of(c"page"));
        }
    }
    if c_api::resolved() == 0 {
        c_api::resolve();
    }
    let page = STATE.page.get();
    if patch::protect_code(page, PAGE_BYTES, patch::PAGE_READWRITE).is_none() {
        return fail(CText::of(c"page"));
    }
    page.store_plain::<u64>(c_api::wait_entry().value() as u64);
    if patch::protect_code(page, PAGE_BYTES, PAGE_READONLY).is_none() {
        return fail(CText::of(c"page"));
    }
    STATE.state.swap(IDLE, Ordering::SeqCst);
    STATE.active.swap(1, Ordering::SeqCst);
    if !site_swap(disp_to(image::p(WAIT_IAT)), disp_to(page.as_c())) {
        STATE.active.swap(0, Ordering::SeqCst);
        return fail(CText::of(c"site_swap"));
    }
    c_api::set_installed(1);
    STATE.restored.set(0);
    STATE.stage.set(CText::of(c"installed"));
    true
}

/// C's rmid_check: not installed: no failure so far; installed: no failure and the site still ours ("site_changed"
/// noted otherwise).
pub fn check() -> bool {
    if c_api::installed() == 0 {
        return STATE.failures.load(Ordering::SeqCst) == 0;
    }
    if STATE.failures.load(Ordering::SeqCst) != 0 {
        return false;
    }
    if site_state() != 1 {
        return fail(CText::of(c"site_changed"));
    }
    true
}

/// C's rmid_tick_check (every gate tick, main thread): installed once the render-only frames are ready, then
/// checked; false stops the gate (RMID_STOP_REASON).
pub fn tick_check() -> bool {
    if STATE.armed.get() == 0 {
        return true;
    }
    if c_api::installed() == 0 && STATE.failed.get() == 0 && c_api::rf_ready() != 0 && !install() {
        return false;
    }
    check()
}

/// C's rmid_restore (finish()): no new midstep; the site back by CAS when it is still ours (a foreign value stays);
/// stage "stopped" unless it failed.
pub fn restore() {
    STATE.active.swap(0, Ordering::SeqCst);
    STATE.deferred.set(0);
    if c_api::installed() == 0 {
        return;
    }
    if site_state() == 1 && site_swap(disp_to(STATE.page.get().as_c()), disp_to(image::p(WAIT_IAT))) {
        c_api::set_installed(0);
        STATE.restored.set(1);
    }
    if STATE.armed.get() != 0 && !STATE.stage.get().is(c"failed") {
        STATE.stage.set(CText::of(c"stopped"));
    }
}
