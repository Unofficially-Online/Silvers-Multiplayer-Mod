//! The decision per redirected export call (ux_record; our page's common handler asks it on every call, any
//! thread): call the export or refuse it, capture a relayed call, and the census rows of the first calls.
use x4::{Address, Ordering, os};

use super::c_api;
use super::captures_write::write_capture;
use super::state::{STATE, bump};
use super::types::{
    ADMITTED_PHASE, MODE_BLOCK, RING, ROWS_PER_EXPORT, ROWS_PER_TICK, THREAD_MAIN, THREAD_OTHER, THREAD_UI,
};

/// The census row's thread number of the calling thread.
fn thread_number() -> u8 {
    let id = os::thread_id();
    if id == c_api::ui_thread() {
        THREAD_UI
    } else if id == c_api::main_thread() {
        THREAD_MAIN
    } else {
        THREAD_OTHER
    }
}

/// One census row for a call of hooked export `index` in `tick`.
fn write_row(index: u32, tick: u64, refuse: bool) {
    let at = STATE.rows.fetch_add(1, Ordering::SeqCst);
    let row = &STATE.ring[(at as u64 % RING as u64) as usize];
    row.ready.swap(-1, Ordering::SeqCst);
    row.tick.set(tick);
    row.index.set(index);
    row.thread.set(thread_number());
    row.blocked.set(u8::from(refuse));
    row.ready.swap(at, Ordering::SeqCst);
}

/// 1: call the export; 0: refuse it (the common handler returns 0). Only a call in an admitted frame outside a
/// relay bracket counts: a UI write the other clients do not see.
pub fn resolve_call(index: u32, frame: Address) -> u32 {
    if index >= STATE.count.get() {
        return 1;
    }
    if !(c_api::active() != 0 && c_api::boot_phase() == ADMITTED_PHASE) {
        bump(&STATE.boot_calls);
        return 1;
    }
    if STATE.relay_depth.load(Ordering::SeqCst) != 0 {
        bump(&STATE.relayed);
        return 1;
    }
    let i = index as usize;
    let n = bump(&STATE.calls[i]);
    let relay =
        STATE.mode.get() == MODE_BLOCK && STATE.kinds.at2(i, 0) != 0 && os::thread_id() == c_api::ui_thread();
    let refuse = STATE.mode.get() == MODE_BLOCK && (STATE.block.at(i) != 0 || relay);
    if refuse {
        bump(&STATE.blocked);
    }
    if relay {
        write_capture(index, frame);
    }
    let pass = u32::from(!refuse);
    if n > ROWS_PER_EXPORT {
        return pass;
    }
    let tick = c_api::issued();
    if tick != STATE.tick_seen.get() {
        STATE.tick_seen.set(tick);
        STATE.tick_rows.swap(0, Ordering::SeqCst);
    }
    if bump(&STATE.tick_rows) > ROWS_PER_TICK {
        bump(&STATE.dropped);
        return pass;
    }
    write_row(index, tick, refuse);
    pass
}
