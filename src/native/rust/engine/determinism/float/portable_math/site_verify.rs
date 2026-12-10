//! Who holds each entry, the pinned entry functions (our jump read as X4's bytes), the stub page, and the tick
//! check (C: pmath_state, pmath_pins, pmath_page_ok, pmath_owned, pmath_check).
use x4::{CText, Ordering};

use super::bytes_write::{entry_at, patch_bytes, stub_at, stub_bytes};
use super::c_api;
use super::state::STATE;
use super::types::{COUNT, JUMP_BYTES, PIN_COPY, STUB};

/// Entry `i`: 0 X4's bytes, 1 our jump, -1 anything else (raw bytes: code is always readable).
pub fn state_of(i: usize) -> i32 {
    let now = entry_at(i).load_plain::<[u8; JUMP_BYTES]>();
    if now == STATE.original.get()[i] {
        return 0;
    }
    if STATE.page.get().is_null() {
        return -1;
    }
    if now == patch_bytes(i) { 1 } else { -1 }
}

/// Entry `i`'s function hashes to its pin, our five bytes read as X4's; false on a size past the copy.
fn pin_ok(i: usize) -> bool {
    let size = c_api::site_size(i) as usize;
    if size > PIN_COPY {
        return false;
    }
    STATE.copy.with_mut(|copy| {
        let entry = entry_at(i);
        for (k, byte) in copy[..size].iter_mut().enumerate() {
            *byte = entry.offset(k).load_plain::<u8>(); // raw, as C's memcpy
        }
        if STATE.installed.is_set() {
            if copy[..JUMP_BYTES] != patch_bytes(i) {
                return false;
            }
            copy[..JUMP_BYTES].copy_from_slice(&STATE.original.get()[i]);
        }
        x4::mem::hash_ok_c(&copy[..size], c_api::site_sha(i))
    })
}

/// Every entry function hashes to its pin (C's pmath_pins).
pub fn pins_ok() -> bool {
    (0..COUNT).all(pin_ok)
}

/// The page holds every stub we would write.
pub fn page_ok() -> bool {
    !STATE.page.get().is_null() && (0..COUNT).all(|i| stub_at(i).load_plain::<[u8; STUB]>() == stub_bytes(i))
}

/// Not installed, or every entry holds our jump and the page our stubs.
pub fn owned() -> bool {
    if !STATE.installed.is_set() {
        return true;
    }
    (0..COUNT).all(|i| state_of(i) == 1) && page_ok()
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
