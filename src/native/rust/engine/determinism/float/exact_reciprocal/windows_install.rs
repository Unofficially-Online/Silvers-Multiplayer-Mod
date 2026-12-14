//! Every window switched to our jump (install) or back with every other thread held by the thread freezer (kept
//! C) and none inside a window; a partial switch is rolled back (C: xrcp_windows_clear, xrcp_switch).
use x4::image::{address, base, rva900_of};
use x4::thread::{CONTROL, Handle, sleep};
use x4::{Address, Ordering};

use super::bytes_write::patch_bytes;
use super::c_api;
use super::state::STATE;
use super::types::{IMAGE_END, SWITCH_ATTEMPTS, WINDOWS};
use super::windows_find::first_ending_after;

/// Frozen thread `thread` stands strictly inside no window; false when its registers are unreadable.
fn thread_clear(thread: Option<Handle>) -> bool {
    let Some(context) = thread.and_then(|t| t.context(CONTROL)) else {
        return false;
    };
    let rip = context.rip() as usize;
    if rip <= base() as usize || rip >= address(IMAGE_END).value() {
        return true;
    }
    let rva = rva900_of(Address::new(rip));
    let first = first_ending_after(rva);
    if first < WINDOWS {
        let start = c_api::window_rva(first) as usize;
        if rva > start && rva < start + c_api::window_length(first) {
            return false;
        }
    }
    true
}

/// No frozen thread stands strictly inside a window.
fn windows_clear() -> bool {
    (0..c_api::frozen_count()).all(|t| thread_clear(c_api::frozen_thread(t)))
}

/// Window `i` swapped from X4's bytes to ours (`install`) or back; whether the bytes were as expected.
fn swap_window(i: usize, install: bool) -> bool {
    let length = c_api::window_length(i);
    let ours = patch_bytes(i);
    let original = STATE.original.at(i);
    let (expected, value) = if install { (original, ours) } else { (ours, original) };
    c_api::swap_bytes(c_api::window_rva(i), &expected[..length], &value[..length])
}

/// Every window to ours (`install`) or back, tried up to SWITCH_ATTEMPTS times while a thread stands in a window;
/// the view flag follows the windows. 1 done, 0 nothing changed, -1 partial and stuck.
pub fn switch(install: bool) -> i32 {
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
        let mut ok = true;
        while done < WINDOWS {
            if !swap_window(done, install) {
                ok = false;
                break;
            }
            STATE.patched.set_at(done, u8::from(install));
            if install {
                STATE.any.store(1, Ordering::SeqCst);
            }
            done += 1;
        }
        let mut stuck = false;
        if !ok {
            for i in 0..done {
                if swap_window(i, !install) {
                    STATE.patched.set_at(i, u8::from(!install));
                } else {
                    stuck = true;
                }
            }
        }
        let any = STATE.patched.get().iter().fold(0u8, |any, p| any | p);
        STATE.any.store(i32::from(any), Ordering::SeqCst);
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
