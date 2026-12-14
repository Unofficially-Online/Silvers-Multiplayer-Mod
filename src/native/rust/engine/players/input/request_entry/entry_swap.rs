//! The entry's first eight bytes swapped (C's request_swap); the pilot inputs install and restore with it.
use x4::data::velocity_controller::function::REQUEST;
use x4::{image, patch};

/// X4's entry from `expected` to `value` by one compare-and-swap (patch::swap_code); false when the
/// protection change is refused or the word did not hold `expected`.
pub fn swap(expected: u64, value: u64) -> bool {
    patch::swap_code::<u64>(image::address(REQUEST.rva), expected, value)
}
