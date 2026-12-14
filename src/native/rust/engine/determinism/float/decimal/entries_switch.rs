//! Both entries switched to our jump (install) or back with every other thread held by the thread freezer (kept
//! C) and none inside an entry's five bytes; a partial switch is rolled back (C: pdec_windows_clear, pdec_switch,
//! pdec_switch_once).
use x4::Ordering;
use x4::thread::{CONTROL, Handle, sleep};

use super::c_api;
use super::jump_bytes::{entry_at, patch_bytes};
use super::state::STATE;
use super::types::{COUNT, JUMP_BYTES, SWITCH_ATTEMPTS};

/// Frozen thread `thread` stands strictly inside no entry; false when its registers are unreadable.
fn thread_clear(thread: Option<Handle>) -> bool {
    let Some(context) = thread.and_then(|t| t.context(CONTROL)) else {
        return false;
    };
    let rip = context.rip() as usize;
    (0..COUNT).all(|i| {
        let entry = entry_at(i).value();
        !(rip > entry && rip < entry + JUMP_BYTES)
    })
}

/// No frozen thread stands strictly inside an entry.
fn entries_clear() -> bool {
    (0..c_api::frozen_count()).all(|t| thread_clear(c_api::frozen_thread(t)))
}

/// Entry `i` swapped from X4's bytes to ours (`install`) or back; whether the bytes were as expected.
fn swap_entry(i: usize, install: bool) -> bool {
    let ours = patch_bytes(i);
    let original = STATE.original.at(i);
    let (expected, value) = if install { (original, ours) } else { (ours, original) };
    c_api::swap_bytes(c_api::site_rva(i), &expected, &value)
}

/// One switch, tried up to SWITCH_ATTEMPTS times while a thread stands in an entry. 1 switched, 0 nothing
/// changed, -1 partial and stuck.
fn switch_once(install: bool) -> i32 {
    for _ in 0..SWITCH_ATTEMPTS {
        if !c_api::freeze() {
            return 0;
        }
        if !entries_clear() {
            c_api::thaw();
            STATE.busy.bump();
            sleep(1);
            continue;
        }
        let done = (0..COUNT).take_while(|&i| swap_entry(i, install)).count();
        let ok = done == COUNT;
        let mut stuck = false;
        if !ok {
            for i in 0..done {
                if !swap_entry(i, !install) {
                    stuck = true;
                }
            }
        }
        c_api::thaw();
        return if ok {
            1
        } else if stuck {
            -1
        } else {
            0
        };
    }
    0
}

/// Both entries to ours (`install`) or back; the view flag goes on before an install and off after an install
/// that changed nothing or a restore that succeeded. 1 switched, 0 nothing changed, -1 partial and stuck.
pub fn switch(install: bool) -> i32 {
    if install {
        STATE.any.store(1, Ordering::SeqCst);
    }
    let r = switch_once(install);
    if (install && r == 0) || (!install && r == 1) {
        STATE.any.store(0, Ordering::SeqCst); // both entries original again
    }
    r
}
