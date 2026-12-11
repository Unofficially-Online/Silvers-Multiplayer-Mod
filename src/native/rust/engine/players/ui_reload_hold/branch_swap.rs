//! The branch's word swapped by one compare-and-swap (C's uirh_swap).
use x4::patch;

use super::state::STATE;

/// The 8 bytes at the site from `expected` to `value` (patch::swap_code: writable, one compare-and-swap, flushed):
/// false without a site, when the protection change is refused, or when the word did not hold `expected`.
pub fn swap(expected: u64, value: u64) -> bool {
    let site = STATE.site.get();
    if site.is_null() {
        return false;
    }
    patch::swap_code::<u64>(site, expected, value)
}
