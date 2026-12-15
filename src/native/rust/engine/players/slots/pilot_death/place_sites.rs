//! The eight calls that announce the player's place, all sharing a single stub.
use core::ffi::c_char;

use x4::Row;

use super::c_api;

/// Number of call sites in the parent change.
pub const SITES: u32 = 8;

/// Undo the successful prefix in reverse order on the first refusal.
pub fn install() {
    if c_api::place_installed() != 0
        || c_api::forward_on() == 0
        || c_api::page().is_null()
        || c_api::place_pin() == 0
    {
        return;
    }
    for i in 0..SITES {
        if c_api::place_patch(i) == 0 {
            for previous in (0..i).rev() {
                c_api::place_unpatch(previous);
            }
            return;
        }
    }
    c_api::place_set(1);
}

/// Stop observing before teardown. Each failed restore immediately reasserts the installed flag.
pub fn restore() {
    if c_api::place_installed() == 0 {
        return;
    }
    c_api::place_set(0);
    for i in 0..SITES {
        if c_api::place_unpatch(i) == 0 {
            c_api::place_set(1);
        }
    }
}

/// Place counters in listener order, with the first player's count separate.
pub fn status(out: *mut c_char, capacity: usize) -> i32 {
    let mut row = Row::begin_c(out, capacity);
    row.append_text(" place=").append_int(c_api::place_installed());
    row.append_text("/").append_i64(c_api::place_seen());
    row.append_text("/").append_i64(c_api::place_own());
    row.append_text("/").append_i64(c_api::place_body());
    row.append_text("/").append_i64(c_api::place_forwarded());
    row.append_text("/").append_i64(c_api::place_unscoped());
    row.append_text("/").append_i64(c_api::place_denied());
    row.append_text(" place1=").append_i64(c_api::place1_posts());
    row.end()
}
