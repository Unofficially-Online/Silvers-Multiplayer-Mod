//! Decide and account for a request under the same lock as portable math's freezer.
use ::x4::os;

use super::access_check::{INVALID_ADDRESS, PAGE, range};
use super::{c_api, pages_track};

/// The first page supplies the answer only when every page succeeded. Earlier changes are never rolled back.
fn change_range(first: usize, last: usize, protect: u32, caller: usize) -> Option<u32> {
    let mut page = first;
    let mut told = 0;
    loop {
        let Some((was, _)) = c_api::query(page) else {
            os::set_last_error(INVALID_ADDRESS);
            return None;
        };
        let previous = pages_track::change(page, protect, was, caller)?;
        if page == first {
            told = previous;
        }
        if page == last {
            return Some(told);
        }
        page = page.wrapping_add(PAGE);
    }
}

/// Preserve the original Windows result on either passthrough path and the old word on a tracked failure.
pub fn apply(address: usize, size: usize, protect: u32, old: usize, caller: usize) -> i32 {
    c_api::called();
    let Some((first, last)) = range(address, size, protect, old) else {
        return c_api::pass(address, size, protect, old);
    };
    c_api::enter();
    let result = if pages_track::any_runs(first, last) != Some(true) {
        c_api::pass(address, size, protect, old)
    } else if let Some(previous) = change_range(first, last, protect, caller) {
        c_api::tell(old, previous);
        1
    } else {
        c_api::failed();
        0
    };
    c_api::leave();
    result
}
