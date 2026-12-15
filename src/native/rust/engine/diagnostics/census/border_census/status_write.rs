//! The BORDER_CENSUS status row.
use core::ffi::c_int;

use x4::Row;

use super::state::{NAMES, STATE};

/// on= first= rows= full= then the scopes counted per kind.
pub fn status(row: &mut Row<'_>) -> c_int {
    row.int("on", STATE.on.raw());
    row.u64("first", STATE.first.get());
    row.uint("rows", STATE.used.get());
    row.u64("full", STATE.full.get());
    for (k, name) in NAMES.iter().enumerate() {
        if !row.fits() {
            break;
        }
        row.key(name);
        row.append_u64(STATE.counts.at(k));
    }
    row.end()
}
