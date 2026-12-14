//! Find GetUp in the current guard table and keep its index only while we own the entry.
use x4::CText;

use super::c_api::{self, MAX_ENTRIES};

/// The first GetUp export, bounded by both the current table length and the claim array.
fn get_up() -> Option<u32> {
    let mut index = 0;
    while index < c_api::count() && index < MAX_ENTRIES {
        if c_api::is_export(index, CText::of(c"GetUp")) != 0 {
            return Some(index);
        }
        index += 1;
    }
    None
}

/// Claim the menu action at arming, keeping the guard's reason when another family holds it.
pub fn arm() -> i32 {
    c_api::set_entry(u32::MAX);
    let Some(index) = get_up() else {
        return c_api::refuse(CText::of(c"foot_guard_entry"));
    };
    c_api::set_entry(index);
    if c_api::claim(c_api::entry()) == 0 {
        c_api::write_reason();
        c_api::set_entry(u32::MAX);
        return 0;
    }
    1
}

/// Each live pass checks both the claimed bit and the identity of the registered handler.
pub fn ready() -> bool {
    c_api::entry() < MAX_ENTRIES && c_api::claimed(c_api::entry()) != 0 && c_api::ours(c_api::entry()) != 0
}
