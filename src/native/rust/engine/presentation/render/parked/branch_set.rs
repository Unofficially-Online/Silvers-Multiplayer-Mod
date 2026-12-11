//! The branch byte in X4's frame tick (C's park_site, park_swap): X4's je draws the picture, our jmp leaves it out.
use x4::data::frame;
use x4::{Address, image, patch};

/// The branch byte: the pinned present block's start plus the branch's distance (C's X4P(PARK_PIN) + PARK_BRANCH).
pub fn site() -> Address {
    image::address(frame::proposed::site::TICK_PRESENT_SITE.rva)
        .offset(frame::proposed::TICK_DRAW_BRANCH_SITE_SIZE as usize)
}

/// The byte from `expected` to `value` by one compare-and-swap (the code made writable, its protection put back,
/// the byte flushed): false when it did not hold `expected`.
pub fn swap(expected: u8, value: u8) -> bool {
    patch::swap_code::<u8>(site(), expected, value)
}
