//! Who holds each entry, the stubs, the pinned readers (X4's bytes hashed against the table's digests) and the
//! tick check (C: pdec_state, pdec_page_ok, pdec_pins, pdec_owned, pdec_check).
use x4::mem::hash_ok_c;
use x4::{CText, Ordering};

use super::c_api;
use super::jump_bytes::{entry_at, patch_bytes, stub_bytes};
use super::state::STATE;
use super::types::{COUNT, JUMP_BYTES, PIN_COPY, STUB};

/// Entry `i`'s first bytes as the image holds them now (raw: code is always readable, and the gate's own read
/// would show X4's bytes through the view).
fn entry_now(i: usize) -> [u8; JUMP_BYTES] {
    entry_at(i).load_plain::<[u8; JUMP_BYTES]>()
}

/// Entry `i`: 0 X4's bytes, 1 our jump, -1 anything else.
pub fn state_of(i: usize) -> i32 {
    let now = entry_now(i);
    if now == STATE.original.at(i) {
        return 0;
    }
    if STATE.page.get().is_none() {
        return -1;
    }
    if now == patch_bytes(i) { 1 } else { -1 }
}

/// The page holds both stubs as they must be.
pub fn page_ok() -> bool {
    let Some(page) = STATE.page.get() else {
        return false;
    };
    (0..COUNT).all(|i| page.holds((STUB * i) as u32, &stub_bytes(i)))
}

/// Reader `i`'s bytes, copied raw into the pins' copy (our jump, when installed, swapped back for X4's first
/// bytes), hash to the table's digest.
fn pin_ok(i: usize) -> bool {
    let size = c_api::site_size(i);
    if size > PIN_COPY {
        return false;
    }
    let at = entry_at(i);
    STATE.pin_copy.with_mut(|copy| {
        for (k, byte) in copy.iter_mut().enumerate().take(size) {
            *byte = at.offset(k).load_plain::<u8>();
        }
        if STATE.installed.is_set() {
            if copy[..JUMP_BYTES] != patch_bytes(i) {
                return false;
            }
            copy[..JUMP_BYTES].copy_from_slice(&STATE.original.at(i));
        }
        hash_ok_c(&copy[..size], c_api::site_sha(i))
    })
}

/// Both readers are pinned (C's pdec_pins).
pub fn pins_ok() -> bool {
    (0..COUNT).all(pin_ok)
}

/// Not installed, or both entries hold our jumps and the page both stubs.
pub fn owned() -> bool {
    if !STATE.installed.is_set() {
        return true;
    }
    if !(0..COUNT).all(|i| state_of(i) == 1) {
        return false;
    }
    page_ok()
}

/// Gate tick: false on any earlier failure or a changed entry or stub (the gate stops with STOP_REASON).
pub fn check() -> bool {
    if STATE.failures.load(Ordering::SeqCst) != 0 {
        return false;
    }
    if !owned() {
        STATE.stage.set(CText::of(c"site_changed"));
        STATE.failures.fetch_add(1, Ordering::SeqCst);
        return false;
    }
    true
}
