//! The UI guard's FFI entry of an export's name.
use x4::CText;

use super::c_api;
use super::types::NO_INDEX;

/// The guard's FFI entry named `name`, NO_INDEX none (uiinv_entry_of; a NULL name faults in strcmp as C's).
pub fn entry_of(name: CText) -> u32 {
    let mut i = 0;
    while i < c_api::guard_count() && i < c_api::guard_max() {
        if c_api::guard_entry_is(i, name) != 0 {
            return i;
        }
        i += 1;
    }
    NO_INDEX
}
