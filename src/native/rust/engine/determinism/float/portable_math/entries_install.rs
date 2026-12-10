//! Every entry switched to our jump (install) or back with every other thread held by the thread freezer (kept
//! C) and none inside a five-byte window; a partial switch is rolled back (C: pmath_bounds, pmath_windows_clear,
//! pmath_switch, pmath_switch_once).
use x4::thread::{CONTROL, sleep};
use x4::{Ordering, thread::Handle};

use super::bytes_write::{entry_at, patch_bytes};
use super::c_api;
use super::state::STATE;
use super::types::{COUNT, JUMP_BYTES, SWITCH_ATTEMPTS};

/// The RVA span of the entries' first five bytes, for the gate's patch view.
fn set_bounds() {
    let mut lo = usize::MAX;
    let mut hi = 0usize;
    for i in 0..COUNT {
        let rva = c_api::site_rva(i) as usize;
        if rva < lo {
            lo = rva;
        }
        if rva + JUMP_BYTES > hi {
            hi = rva + JUMP_BYTES;
        }
    }
    STATE.lo.set(lo);
    STATE.hi.set(hi);
}

/// Frozen thread `thread` stands inside no entry's [entry+1, entry+5); false when its registers are unreadable.
fn thread_clear(thread: Option<Handle>) -> bool {
    let Some(context) = thread.and_then(|t| t.context(CONTROL)) else {
        return false;
    };
    let rip = context.rip() as usize;
    (0..COUNT).all(|k| {
        let entry = entry_at(k).value();
        !(rip > entry && rip < entry + JUMP_BYTES)
    })
}

/// No frozen thread stands inside an entry's window.
fn windows_clear() -> bool {
    (0..c_api::frozen_count()).all(|i| thread_clear(c_api::frozen_thread(i)))
}

/// Entry `i` swapped from X4's bytes to ours (`install`) or back; whether the bytes were as expected.
fn swap_entry(i: usize, install: bool) -> bool {
    let ours = patch_bytes(i);
    let original = STATE.original.get()[i];
    let (expected, value) = if install { (original, ours) } else { (ours, original) };
    c_api::swap_bytes(c_api::site_rva(i), &expected, &value)
}

/// One switch, tried up to SWITCH_ATTEMPTS times while a thread stands in a window: 1 done, 0 refused (nothing
/// changed), -1 partial and stuck.
fn switch_once(install: bool) -> i32 {
    for _ in 0..SWITCH_ATTEMPTS {
        STATE.attempts.set(STATE.attempts.get().wrapping_add(1));
        if !c_api::freeze() {
            return 0;
        }
        if !windows_clear() {
            c_api::thaw();
            STATE.busy.set(STATE.busy.get().wrapping_add(1));
            sleep(1);
            continue;
        }
        let mut done = 0;
        while done < COUNT && swap_entry(done, install) {
            done += 1;
        }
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

/// Every entry to ours (`install`) or back: the patch view turned on before an install and off when every entry
/// is X4's again; 1 done, 0 refused, -1 partial and stuck.
pub fn switch(install: bool) -> i32 {
    if install {
        set_bounds();
        STATE.any.store(1, Ordering::SeqCst);
    }
    let r = switch_once(install);
    if (install && r == 0) || (!install && r == 1) {
        STATE.any.store(0, Ordering::SeqCst); // every entry original again
    }
    r
}
