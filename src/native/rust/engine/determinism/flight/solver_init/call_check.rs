//! The sites' calls as they are: which target each call has (X4's, ours, or another), a site's pinned window
//! hashed with X4's original calls put back, and a site found by its call (C: sinit_image, sinit_on,
//! sinit_find, sinit_rel_at, sinit_rel, sinit_one_state, sinit_call_state, sinit_pin_ok, sinit_pins_ok).
use x4::Address;
use x4::data::memory::function::ALLOCATE;
use x4::image::address_in;
use x4::mem::{hash_ok_c, image_slice};

use super::c_api::site;
use super::page_write::thunk;
use super::state::STATE;
use super::types::{SITES, WINDOW_MAX};

/// The image the call sites are read from: a test's stand-in, else the image (C's sinit_image).
pub fn image() -> Address {
    let test = STATE.arming.test_image.get();
    if test.is_null() { Address::new(x4::image::base() as usize) } else { test }
}

/// Site `i`'s family is patched: not in the skip mask (C's sinit_on).
pub fn on(i: usize) -> bool {
    (STATE.arming.skip_mask.get() >> (u32::from(site(i).cat) & 31)) & 1 == 0
}

/// The site whose call is at `call` (the table is sorted by call); None when no site has it (C's sinit_find).
pub fn find(call: u32) -> Option<usize> {
    let (mut lo, mut hi) = (0, SITES);
    while lo < hi {
        let mid = (lo + hi) / 2;
        if site(mid).call < call {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    (lo < SITES && site(lo).call == call).then_some(lo)
}

/// The rel32 a call at `at` needs to reach `target`, cut to 32 bits as C's cast does (C's sinit_rel_at).
pub fn rel_at(at: u32, target: usize) -> i32 {
    (target as isize).wrapping_sub(address_in(image(), at).value() as isize + 5) as i32
}

/// The rel32 site `i`'s call needs to reach `target` (C's sinit_rel).
pub fn rel(i: usize, target: usize) -> i32 {
    rel_at(site(i).call, target)
}

/// One call's state: 0 its original target, 1 ours (`ours` 0: none), -1 anything else (C's sinit_one_state).
pub fn one_state(at: u32, original: usize, ours: usize) -> i32 {
    let now = image_slice(address_in(image(), at).as_c(), 5);
    if now[0] != 0xe8 {
        return -1;
    }
    let d = i32::from_le_bytes([now[1], now[2], now[3], now[4]]);
    if d == rel_at(at, original) {
        return 0;
    }
    if ours != 0 && d == rel_at(at, ours) { 1 } else { -1 }
}

/// Site `i`'s state: 0 original, 1 ours (an allocation site: its allocation call ours, its constructor call
/// original; an in-place site: its constructor call ours), -1 anything else (C's sinit_call_state).
pub fn call_state(i: usize) -> i32 {
    let s = site(i);
    let img = image();
    let page = STATE.arming.page.get().value();
    if s.alloc == 0 {
        return one_state(s.call, address_in(img, s.ctor).value(), page);
    }
    if s.ctor != 0 && one_state(s.call, address_in(img, s.ctor).value(), 0) != 0 {
        return -1; // inline: none
    }
    let ours = if page == 0 { 0 } else { thunk(i).value() };
    one_state(s.alloc, address_in(img, ALLOCATE.rva).value(), ours)
}

/// A rel32 put into the window's copy at a call's displacement (the call at `call`, the window at `window`).
fn put_rel(copy: &mut [u8], window: u32, call: u32, rel: i32) {
    let at = (call - window) as usize + 1;
    copy[at..at + 4].copy_from_slice(&rel.to_le_bytes());
}

/// Site `i`'s window hashes to its pin with X4's original calls in the copy, and its calls are X4's or ours
/// (C's sinit_pin_ok).
pub fn pin_ok(i: usize) -> bool {
    let s = site(i);
    let size = usize::from(s.wsize);
    if size > WINDOW_MAX || call_state(i) < 0 {
        return false;
    }
    let img = image();
    let mut copy = [0u8; WINDOW_MAX];
    copy[..size].copy_from_slice(image_slice(address_in(img, s.window).as_c(), size));
    if s.ctor != 0 {
        put_rel(&mut copy, s.window, s.call, rel(i, address_in(img, s.ctor).value()));
    }
    if s.alloc != 0 {
        put_rel(&mut copy, s.window, s.alloc, rel_at(s.alloc, address_in(img, ALLOCATE.rva).value()));
    }
    hash_ok_c(&copy[..size], s.sha.as_ptr())
}

/// Every site's window holds its pin (C's sinit_pins_ok).
pub fn pins_ok() -> bool {
    (0..SITES).all(pin_ok)
}
