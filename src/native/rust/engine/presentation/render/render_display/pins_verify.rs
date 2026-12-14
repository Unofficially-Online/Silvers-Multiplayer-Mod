//! Cache the complete pin decision and keep the first display failure.
use x4::{CText, image};

use super::{c_api as c, x4_needs};

/// Stop on the first failed hash and remember either answer.
pub fn pins() -> bool {
    if c::pins_checked.get() == 0 {
        let valid = x4_needs::pins()
            .into_iter()
            .enumerate()
            .all(|(i, rva)| c::hash(i as u32, image::address(rva)) != 0);
        c::pins_checked.set(if valid { 1 } else { -1 });
    }
    c::pins_checked.get() == 1
}

/// Keep the initial reason while reporting every failure to the interlocked counter.
pub fn fail(why: CText) -> i32 {
    if c::no_reason() != 0 {
        c::set_why(why);
    }
    c::set_stage(CText::of(c"failed"));
    c::count_failure();
    0
}
