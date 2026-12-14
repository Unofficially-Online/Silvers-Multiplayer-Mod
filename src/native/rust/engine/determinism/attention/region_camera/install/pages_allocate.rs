//! Both pages must be reachable from every load, call and jump, even for groups that are still off.
use x4::{Address, image};

use super::super::c_api;
use super::super::types::{CALLS, JUMPS, SITES};
use super::super::x4_needs::{CALL_SITES, JUMP_SITES, LOADS};

/// The camera probes one Windows allocation granule at a time.
const STEP: usize = 65536;
/// Stop before reaching this distance on either side of the first load.
const LIMIT: usize = 0x7000_0000;

/// Check both endpoints, including the byte just past the allocation, in original table order.
fn fits(page: Address, size: u32) -> bool {
    let end = page.offset(size as usize);
    let reaches = |rva, length| c_api::in_reach(rva, length, page) && c_api::in_reach(rva, length, end);
    (0..SITES).all(|i| reaches(LOADS.at(i).rva, 7))
        && (0..CALLS as usize).all(|i| reaches(CALL_SITES.at(i).rva, 5))
        && (0..JUMPS as usize).all(|i| reaches(JUMP_SITES.at(i).rva, 5))
}

/// Search below then above the first load. The stub page must start RX, even on a rejected candidate.
pub fn near(size: u32, protect: u32) -> Address {
    let first = image::address(LOADS.at(0).rva);
    let anchor = Address::new(first.value() & !(STEP - 1));
    for distance in (STEP..LIMIT).step_by(STEP) {
        for at in [anchor.offset(distance.wrapping_neg()), anchor.offset(distance)] {
            let page = c_api::allocate_at(at, size, protect);
            if page.is_null() {
                continue;
            }
            if fits(page, size) {
                return page;
            }
            c_api::release_page(page);
        }
    }
    Address::NULL
}
