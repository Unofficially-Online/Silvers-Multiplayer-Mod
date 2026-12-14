//! Both entries, or both transform calls, switched to ours (install) or back, every other thread held by the
//! thread freezer (kept C), all or none: a switch half done is undone (C: scw_xform_switch, scw_switch).
use x4::Ordering;
use x4::thread::sleep;

use super::c_api::{self, ENTRY_RVAS, XFORM_SITE_RVAS};
use super::site_verify::{patch_bytes, xform_rel, xform_stub, xform_target};
use super::state::STATE;
use super::types::{ENTRIES, ENTRY_BYTES, ORIGINAL, SWITCH_ATTEMPTS, XFORM_SITES};

/// Transform site `i`'s displacement X4's (false) or ours (true).
fn xform_disp(i: usize, ours: bool) -> [u8; 4] {
    let target = if ours { xform_stub(i) } else { xform_target() };
    xform_rel(i, target).to_le_bytes()
}

/// Transform site `i` swapped from `from_ours` to its other state; whether the bytes were as expected.
fn swap_xform(i: usize, from_ours: bool) -> bool {
    c_api::swap_bytes(XFORM_SITE_RVAS[i] + 1, &xform_disp(i, from_ours), &xform_disp(i, !from_ours))
}

/// Both transform sites to ours (`install`) or back, the other threads held; all or none (C's
/// scw_xform_switch: one attempt; false when the freezer fails).
pub fn switch_xform(install: bool) -> bool {
    if !c_api::freeze() {
        return false;
    }
    let mut done = 0u32;
    let mut ok = true;
    for i in 0..XFORM_SITES {
        if !ok {
            break;
        }
        if swap_xform(i, !install) {
            done |= 1 << i;
        } else {
            ok = false;
        }
    }
    if !ok {
        for i in (0..XFORM_SITES).filter(|i| done & (1 << i) != 0) {
            swap_xform(i, install); // undo
        }
    }
    c_api::thaw();
    ok
}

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
