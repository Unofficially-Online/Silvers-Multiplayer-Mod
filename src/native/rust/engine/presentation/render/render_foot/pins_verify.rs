//! Validate the original display-only engine reads against their image pins.
use x4::image;

use super::{c_api, x4_needs};

/// A failed range skips every later hash, and either outcome is cached.
pub fn pins() -> bool {
    if c_api::pins_checked() == 0 {
        let ok = !c_api::base().is_null()
            && x4_needs::pins()
                .into_iter()
                .enumerate()
                .all(|(i, rva)| c_api::hash(i as u32, image::address(rva)) != 0);
        c_api::set_pins_checked(if ok { 1 } else { -1 });
    }
    c_api::pins_checked() == 1
}
