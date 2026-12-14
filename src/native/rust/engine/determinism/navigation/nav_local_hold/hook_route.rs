//! X4's refresh entered through the stub (C's nrw_hook), on any thread: the store owner first, then the hold,
//! then the watch around X4's original; with none of them X4's original through the trampoline.
use core::ffi::c_void;

use x4::data::{navigation_controller, thread_state};
use x4::os::thread_id;
use x4::{Address, CText, Ordering, Row, gate, image, tls};

use super::before_read::read_before;
use super::c_api;
use super::calls_hold::hold;
use super::phases_find::phase;
use super::rows_write::{frames_write, row, row_kind, text_of};
use super::state::STATE;
use super::types::{Before, FRAMES_BYTES, ROW_BYTES, RefreshFn, Scope, TRAMPOLINE, WATCH_ROW_BYTES};

/// The calling thread's game time (X4's per-thread block once its initialised flag is set); None before.
fn thread_now() -> Option<f64> {
    let block = tls::x4_block();
    if block.is_null() || block.offset(thread_state::INITIALIZED).load_plain::<u8>() == 0 {
        return None;
    }
    Some(block.offset(thread_state::GAME_TIME).load_plain::<f64>())
}

/// The original's test for controller `nav` with selector `sel`, read before it runs at the thread's time.
fn before_now(nav: Address, sel: u32) -> Before {
    let now = thread_now();
    read_before(nav, sel, now.is_some(), now.unwrap_or(0.0))
}

/// The read selector through the word the install found (C's `*nrw_selector`).
fn selected() -> u32 {
    Address::new(STATE.hook.selector.get() as usize).load_plain::<u32>()
}

/// X4's original: the trampoline on our page.
fn original() -> RefreshFn {
    let trampoline = STATE.hook.page.get().offset(TRAMPOLINE);
    trampoline.as_c_fn::<RefreshFn>().expect("the trampoline on the hook's page")
}

/// The tick is inside the watch's window and the owner passes its filter.
fn in_window(tick: u64, before: &Before) -> bool {
    let watch = &STATE.watch;
    let (from, to, owner_only) = (watch.from.get(), watch.to.get(), watch.owner_only.get());
    to != 0 && tick >= from && tick <= to && (owner_only == 0 || before.owner == owner_only)
}

/// The owner filter's frames= text into `frames` (left empty without the filter).
fn frames_for_owner(frames: &mut [u8]) {
    if STATE.watch.owner_only.get() != 0 {
        frames_write(frames);
    }
}

/// The row in `buffer`, `n` of its bytes, to the watch's buffer; 0 bytes (it did not fit): dropped.
fn append(buffer: &[u8], n: i32) {
    match n {
        0 => {
            STATE.watch.dropped.fetch_add(1, Ordering::SeqCst);
        }
        n => c_api::watch_append(buffer, n),
    }
}

/// X4's refresh of controller `nav` called from `ret` (X4's return address): what the caller gets back.
pub fn route(nav: *mut c_void, a2: *mut c_void, a3: *mut c_void, a4: *mut c_void, ret: Address) -> u64 {
    let me = thread_id();
    let ui = me == gate::frame_thread();
    let controller = Address::new(nav as usize);
    let stores = &STATE.stores;
    let storing = stores.counting.load(Ordering::SeqCst) != 0 || stores.owner_on.load(Ordering::SeqCst) != 0;
    if storing && !c_api::walk_call(me) && store_owner_holds(controller, me, ui, ret) {
        return 0; // as the original returns when the cursor is current: nothing written
    }
    if ui && STATE.hold.on.load(Ordering::SeqCst) != 0 {
        let scope = phase();
        if scope != Scope::NONE {
            let now = thread_now();
            let (have_now, now) = (now.is_some(), now.unwrap_or(0.0));
            let caller = image::rva900_of(ret);
            let held = hold(controller, scope, selected(), have_now, now, gate::tick(), caller);
            if held.is_some_and(|answer| answer.held) {
                return 0; // as the original returns when the cursor is current: nothing written
            }
        }
    }
    if STATE.watch.watching.load(Ordering::SeqCst) == 0 {
        return original()(nav, a2, a3, a4);
    }
    watched(nav, a2, a3, a4, ui, ret)
}

/// The store counts and the store owner for a call that would refresh: counted; held unless the thread may
/// refresh (a held call in the watch's window gets a row of scope "owner").
fn store_owner_holds(controller: Address, me: u32, ui: bool, ret: Address) -> bool {
    let before = before_now(controller, selected());
    if !before.would_refresh() {
        return false;
    }
    let held = c_api::holds(me);
    let caller = image::rva900_of(ret);
    let tick = gate::tick();
    if STATE.stores.counting.load(Ordering::SeqCst) != 0 {
        c_api::note(me, caller, controller.value(), held, tick);
    }
    if !held {
        return false;
    }
    if STATE.watch.watching.load(Ordering::SeqCst) != 0 && in_window(tick, &before) {
        let mut frames = [0u8; FRAMES_BYTES];
        frames_for_owner(&mut frames);
        let mut buffer = [0u8; ROW_BYTES];
        let mut text = Row::begin(&mut buffer);
        let (kind, scope) = (CText::of(c"NAV_REFRESH"), CText::of(c"owner"));
        row_kind(&mut text, kind, tick, i32::from(ui), caller, &before, 0, true, scope, text_of(&frames));
        let n = text.end();
        append(&buffer, n);
    }
    true
}

/// The watch around X4's original: the calls counted; a refresh counted, won when the cursor ends at the
/// selector, and in the window a row.
fn watched(
    nav: *mut c_void,
    a2: *mut c_void,
    a3: *mut c_void,
    a4: *mut c_void,
    ui: bool,
    ret: Address,
) -> u64 {
    let watch = &STATE.watch;
    let calls = if ui { &watch.calls_ui } else { &watch.calls_other };
    calls.fetch_add(1, Ordering::SeqCst);
    let controller = Address::new(nav as usize);
    let selector = image::address(navigation_controller::proposed::global::BANK_READ.rva);
    let sel = selector.load_plain::<u32>();
    let before = before_now(controller, sel);
    let caller = image::rva900_of(ret);
    let result = original()(nav, a2, a3, a4);
    if !before.would_refresh() {
        return result;
    }
    let refreshes = if ui { &watch.refresh_ui } else { &watch.refresh_other };
    refreshes.fetch_add(1, Ordering::SeqCst);
    let after = controller.offset(navigation_controller::REFRESHED_BANK).load_plain::<u32>();
    let won = after == sel;
    if !won {
        watch.lost.fetch_add(1, Ordering::SeqCst);
    }
    let tick = gate::tick();
    if in_window(tick, &before) {
        let mut frames = [0u8; FRAMES_BYTES];
        frames_for_owner(&mut frames);
        let mut buffer = [0u8; WATCH_ROW_BYTES];
        let mut text = Row::begin(&mut buffer);
        row(&mut text, tick, i32::from(ui), caller, &before, i32::from(won), text_of(&frames));
        let n = text.end();
        append(&buffer, n);
    }
    result
}
