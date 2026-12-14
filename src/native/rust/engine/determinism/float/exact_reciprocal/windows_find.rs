//! The window a 9.00 RVA falls in: the windows are sorted by RVA (C's binary search, in xrcp_unpatch_copy and
//! xrcp_windows_clear).
use super::c_api;
use super::types::WINDOWS;

/// The first window that does not end at or before 9.00 RVA `rva`; WINDOWS when none.
pub fn first_ending_after(rva: usize) -> usize {
    let mut first = 0;
    let mut last = WINDOWS;
    while first < last {
        let mid = (first + last) / 2;
        if c_api::window_rva(mid) as usize + c_api::window_length(mid) <= rva {
            first = mid + 1;
        } else {
            last = mid;
        }
    }
    first
}
