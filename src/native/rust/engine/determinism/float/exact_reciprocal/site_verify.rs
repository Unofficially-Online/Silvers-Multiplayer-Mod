//! Who holds each window, the pinned windows (X4's bytes hashed against the build's digests), and the tick check
//! (C: xrcp_state, xrcp_digest, xrcp_pins, xrcp_owned, xrcp_check).
use x4::bridge::copy_guarded;
use x4::{CText, Ordering};

use super::bytes_write::{patch_bytes, window_at};
use super::c_api;
use super::state::STATE;
use super::types::{CONSTANT_BYTES, JUMP_BYTES, MAX_WINDOW, WINDOWS};

/// Window `i`'s first `length` bytes as the image holds them now (raw: code is always readable, and the gate's
/// own read would show X4's bytes through the view).
fn bytes_now(i: usize, length: usize) -> [u8; MAX_WINDOW] {
    let at = window_at(i);
    let mut now = [0u8; MAX_WINDOW];
    for (k, byte) in now.iter_mut().enumerate().take(length) {
        *byte = at.offset(k).load_plain::<u8>();
    }
    now
}

/// Window `i`: 0 X4's bytes, 1 our jump, -1 anything else.
pub fn state_of(i: usize) -> i32 {
    let length = c_api::window_length(i);
    let now = bytes_now(i, length);
    if now[..length] == STATE.original.at(i)[..length] {
        return 0;
    }
    if STATE.region.get().is_null() {
        return -1;
    }
    if now[..length] == patch_bytes(i)[..length] { 1 } else { -1 }
}

/// Window `i`'s digest in the running build: the table's (9.00), or the build's from the build table (0: never).
fn digest_of(i: usize) -> u64 {
    if c_api::build_has_digests() == 0 {
        return c_api::table_digest(i);
    }
    if c_api::build_digest_count() as usize == WINDOWS { c_api::build_digest(i) } else { 0 }
}

/// Window `i` is well formed, after the window before it, and X4's bytes there (copied into the originals) hash
/// to its digest (C's `length < 5 || length > XRCP_MAX_WINDOW` kept).
#[allow(clippy::manual_range_contains)]
fn pin_ok(i: usize) -> bool {
    let length = c_api::window_length(i);
    let rva = c_api::window_rva(i);
    if length < JUMP_BYTES
        || length > MAX_WINDOW
        || (i != 0 && rva < c_api::window_rva(i - 1).wrapping_add(c_api::window_length(i - 1) as u32))
    {
        return false;
    }
    let read = STATE.original.with_mut(|original| copy_guarded(&mut original[i][..length], window_at(i)));
    read && digest_of(i) != 0 && c_api::fnv(&STATE.original.at(i)[..length]) == digest_of(i)
}

/// Every window is pinned, in order (C's xrcp_pins).
pub fn pins_ok() -> bool {
    (0..WINDOWS).all(pin_ok)
}

/// Not installed, or every window holds our jump and the region still starts with the emitter's constants.
pub fn owned() -> bool {
    if !STATE.installed.is_set() {
        return true;
    }
    if !(0..WINDOWS).all(|i| state_of(i) == 1) {
        return false;
    }
    let region = STATE.region.get();
    !region.is_null() && region.load_plain::<[u8; CONSTANT_BYTES]>() == c_api::constants()
}

/// Gate tick: false on any earlier failure or a changed window or region (the gate stops with STOP_REASON).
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
