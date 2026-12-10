//! Who holds each place, the pinned blocks (X4's five bytes put back for the hash), our stubs, and the tick check
//! (C: corient_rel, corient_state_of, corient_pins, corient_owned, corient_check).
use x4::image::address;
use x4::{Address, CText, Ordering};

use super::c_api::helper_address;
use super::state::STATE;
use super::stub_write::write_stub;
use super::types::{JUMP_OPCODE, PATCH_BYTES, PIN_COPY, SITES, STUB};

/// Place `i`'s stub on the page.
pub fn stub_at(i: usize) -> Address {
    STATE.page.get().offset(STUB * i)
}

/// Place `i`'s rel32 from the end of its jump to its stub (C's corient_rel: cut to 32 bits).
pub fn rel(i: usize) -> i32 {
    let end = address(STATE.sites.get()[i].rva).value() as i64 + PATCH_BYTES as i64;
    (stub_at(i).value() as i64).wrapping_sub(end) as i32
}

/// Place `i`: 0 X4's bytes, 1 our jump, -1 anything else or unreadable (C's corient_state_of).
pub fn state_of(i: usize) -> i32 {
    let site = STATE.sites.get()[i];
    let Some(now) = address(site.rva).read::<[u8; PATCH_BYTES]>() else {
        return -1;
    };
    if now == site.orig {
        return 0;
    }
    if !STATE.page.get().is_null()
        && now[0] == JUMP_OPCODE
        && i32::from_le_bytes([now[1], now[2], now[3], now[4]]) == rel(i)
    {
        return 1;
    }
    -1
}

/// Every place's block holds X4's bytes, X4's five put back where our jump stands (C's corient_pins).
pub fn pins_ok() -> bool {
    (0..SITES).all(|i| {
        let site = STATE.sites.get()[i];
        let size = site.pin_size as usize;
        let mut copy = [0u8; PIN_COPY];
        if state_of(i) < 0
            || size > PIN_COPY
            || site.rva < site.pin
            || site.rva + PATCH_BYTES as u32 > site.pin + site.pin_size
            || !address(site.pin).read_into(&mut copy[..size])
        {
            return false;
        }
        let at = (site.rva - site.pin) as usize;
        copy[at..at + PATCH_BYTES].copy_from_slice(&site.orig);
        x4::mem::hash_ok_c(&copy[..size], site.pin_sha.as_ptr())
    })
}

/// Not installed, or every place we patched holds our jump and its stub is the one we would write (C's
/// corient_owned).
pub fn owned() -> bool {
    if !STATE.installed.is_set() {
        return true;
    }
    let done = STATE.done.get();
    (0..SITES).filter(|i| done >> i & 1 != 0).all(|i| {
        let mut want = [0u8; STUB];
        let site = STATE.sites.get()[i];
        state_of(i) == 1
            && write_stub(
                &mut want,
                stub_at(i),
                &site,
                i as u32,
                Address::new(x4::image::base() as usize),
                helper_address(),
            ) != 0
            && stub_at(i).load_plain::<[u8; STUB]>() == want
    })
}

/// Every gate tick: false (stop 219) after a failure, or when a place, a stub or a block changed (C's
/// corient_check).
pub fn check() -> bool {
    if STATE.failures.load(Ordering::SeqCst) != 0 {
        STATE.stage.set(CText::of(c"unreadable"));
        return false;
    }
    let why = if !owned() {
        Some(c"site_changed")
    } else if !pins_ok() {
        Some(c"block_changed")
    } else {
        None
    };
    if let Some(why) = why {
        STATE.stage.set(CText::of(why));
        STATE.failures.fetch_add(1, Ordering::SeqCst);
        return false;
    }
    true
}
