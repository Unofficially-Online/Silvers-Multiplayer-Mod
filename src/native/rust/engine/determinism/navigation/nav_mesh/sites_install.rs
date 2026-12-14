//! Claim and restore mesh call displacements, retaining ownership when a reversal fails.
use x4::Address;
use x4::patch::{self, PAGE_EXECUTE_READ, PAGE_EXECUTE_READWRITE};

use super::types::{SITES, STUB_BYTES, WAIT_SITE};
use super::{c_api as c, sites_verify as site, watch_install};

/// Every displacement must reach both ends of the page.
pub fn fits(page: Address) -> bool {
    (0..SITES).all(|i| {
        let next = site::next(i).value() as i64;
        page.value() as i64 - next >= i64::from(i32::MIN)
            && page.offset(STUB_BYTES).value() as i64 - next <= i64::from(i32::MAX)
    })
}

/// Keep the page executable throughout rearming and flush even when the final protection fails.
pub fn write_stubs() -> bool {
    let page = c::stubs.get();
    if patch::protect_code(page, STUB_BYTES, PAGE_EXECUTE_READWRITE).is_none() {
        return false;
    }
    for i in 0..SITES {
        let target = c::target(i);
        let at = site::stub(i);
        if i == WAIT_SITE {
            at.store_plain(target);
        } else {
            at.store_plain([0xffu8, 0x25, 0, 0, 0, 0]);
            at.offset(6).store_plain(target);
        }
    }
    let ok = patch::protect_code(page, STUB_BYTES, PAGE_EXECUTE_READ).is_some();
    patch::flush_code(page, STUB_BYTES);
    ok
}

/// A direct call can span two blocks. The wait's displacement always fits in one.
pub fn split(i: u32) -> bool {
    c::site_length(i) == 5 && site::address(i).offset(1).value() & 15 > 12
}

/// The split transaction needs process-wide write barriers between its two block exchanges.
pub fn replace(i: u32, expected: i32, value: i32) -> bool {
    if split(i) {
        c::split_cas(i, expected, value) != 0
    } else {
        let at = c::site_rva(i).wrapping_add(c::site_length(i)).wrapping_sub(4);
        c::cas_word(at, expected, value) != 0
    }
}

/// Install in site order. A failed attempt gives back every site already taken.
pub fn claim() -> bool {
    for i in 0..SITES {
        if !replace(i, site::original(i), site::relative(i, site::stub(i))) {
            unpatch();
            return false;
        }
        c::owned_sites.set(c::owned_sites.get() | (1 << i));
    }
    true
}

/// Try all owned sites, even if another one changed under us.
pub fn unpatch() -> bool {
    for i in 0..SITES {
        if c::owned_sites.get() & (1 << i) == 0 {
            continue;
        }
        let state = site::state(i);
        if state == 0 || (state == 1 && replace(i, site::relative(i, site::stub(i)), site::original(i))) {
            c::owned_sites.set(c::owned_sites.get() & !(1 << i));
        }
    }
    c::owned_sites.get() == 0
}

/// Check all claimed sites before reading stubs, then verify the optional diagnostic watch.
pub fn owned() -> bool {
    if c::installed.get() == 0 {
        return true;
    }
    for i in 0..SITES {
        if c::owned_sites.get() & (1 << i) != 0 && site::state(i) != 1 {
            return false;
        }
    }
    site::stubs_owned() && watch_install::owned()
}
