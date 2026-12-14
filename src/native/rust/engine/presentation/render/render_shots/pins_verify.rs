//! Check the display-specific image ranges and the movement callback that supplies each step's notes.
use x4::image;

use super::{c_api, x4_needs};

/// Hash all three original ranges before sampling the relocated draw slot.
fn matches_image() -> bool {
    if c_api::base().is_null() {
        return false;
    }
    for (i, rva) in x4_needs::pins().into_iter().enumerate() {
        if c_api::hash(i as u32, image::address(rva)) == 0 {
            return false;
        }
    }
    let Some(at) = c_api::pointer(x4_needs::draw_entry()) else {
        return false;
    };
    at == image::address(x4_needs::DRAW)
}

/// Cache both acceptance and refusal in the original C state.
pub fn pins() -> bool {
    if c_api::pins_checked() == 0 {
        c_api::set_pins_checked(if matches_image() { 1 } else { -1 });
    }
    c_api::pins_checked() == 1
}

/// The Move wrapper must already be installed and its actual C address must still be there.
pub fn move_installed() -> bool {
    if c_api::move_installed() == 0 {
        return false;
    }
    c_api::pointer(image::address(c_api::move_entry())).is_some_and(|at| at == c_api::move_wrapper())
}
