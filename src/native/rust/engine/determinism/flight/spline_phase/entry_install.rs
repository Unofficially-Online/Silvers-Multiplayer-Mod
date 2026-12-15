//! Install or restore both entry jumps while the other threads are frozen.
use x4::Ordering;
use x4::thread::sleep;

use super::c_api::{self, ENTRY_RVAS};
use super::site_verify::patch_bytes;
use super::state::STATE;
use super::types::{ENTRIES, ENTRY_BYTES, ORIGINAL, SWITCH_ATTEMPTS};

/// Entry `i` swapped from X4's bytes to ours (`install`) or back; whether the bytes were as expected.
fn swap_entry(i: usize, install: bool) -> bool {
    let ours = patch_bytes(i);
    let (expected, value): ([u8; ENTRY_BYTES], [u8; ENTRY_BYTES]) =
        if install { (ORIGINAL, ours) } else { (ours, ORIGINAL) };
    c_api::swap_bytes(ENTRY_RVAS[i], &expected, &value)
}

/// Both entries to ours (`install`) or back, the other threads held and none inside an entry's seven bytes; all
/// or none; `any` set before an install, cleared when the entries are not left ours (C's scw_switch).
pub fn switch_entries(install: bool) -> bool {
    if install {
        STATE.any.store(1, Ordering::SeqCst);
    }
    for _ in 0..SWITCH_ATTEMPTS {
        if !c_api::freeze() {
            break;
        }
        if !c_api::window_clear() {
            c_api::thaw();
            sleep(1);
            continue;
        }
        let mut done = 0u32;
        let mut ok = true;
        for k in 0..ENTRIES {
            if !ok {
                break;
            }
            if swap_entry(k, install) {
                done |= 1 << k;
            } else {
                ok = false;
            }
        }
        if !ok {
            for k in (0..ENTRIES).filter(|k| done & (1 << k) != 0) {
                swap_entry(k, !install); // undo
            }
        }
        c_api::thaw();
        if ok != install {
            STATE.any.store(0, Ordering::SeqCst);
        }
        return ok;
    }
    if install {
        STATE.any.store(0, Ordering::SeqCst);
    }
    false
}
