//! Switching to an owner's scope: an owned cue's frame inside another slot's scope leaves that scope for its
//! owner's, and enters it again at its end.
use x4::CText;

use super::c_api;
use super::state::{STATE, count};
use super::switch_rows_write;
use super::types::{FRAME_OUTER_SHIFT, FRAME_SLOT_BITS, SLOTS_U32};

/// Why slot j's scope may not be left for a frame of slot k's (k 1: no scope after it), None when it may.
fn refusal(j: u32, k: u32) -> Option<&'static core::ffi::CStr> {
    if STATE.switch_on.get() == 0 {
        Some(c"off")
    } else if !(2..=SLOTS_U32).contains(&j) || j == k {
        Some(c"scope")
    } else if c_api::slot_player(j).is_null() {
        Some(c"scope_player")
    } else if c_api::presentation_open() != 0 {
        Some(c"presentation")
    } else if c_api::slot_frame_thread() == 0 {
        Some(c"thread")
    } else if k >= 2 && (k > SLOTS_U32 || c_api::slot_player(k).is_null() || c_api::slot_length(k) == 0) {
        Some(c"owner_player")
    } else {
        None
    }
}

/// Leave slot j's scope for a frame of slot k's; true when left (mpp_switch_out).
pub fn switch_out(j: u32, k: u32) -> bool {
    if let Some(why) = refusal(j, k) {
        count(&STATE.counts.switch_refused);
        switch_rows_write::log_row(k, j, CText::of(why));
        return false;
    }
    // Refused, or left with a mismatch (counted there): back in j as it was.
    if c_api::slot_switch_leave(j) == 0 {
        if c_api::scope_slot() == 0 && c_api::slot_switch_enter(j) == 0 {
            count(&STATE.counts.switch_back_fails);
        }
        count(&STATE.counts.switch_refused);
        switch_rows_write::log_row(k, j, CText::of(c"leave"));
        return false;
    }
    count(&STATE.counts.switched);
    switch_rows_write::log_row(k, j, CText::of(c"switched"));
    true
}

/// The frame ends: the scope it left (in its code) is entered again (mpp_switch_back).
pub fn switch_back(code: u32) {
    let j = (code >> FRAME_OUTER_SHIFT) & FRAME_SLOT_BITS;
    if j != 0 && c_api::scope_slot() == 0 && c_api::slot_switch_enter(j) != 0 {
        return;
    }
    count(&STATE.counts.switch_back_fails);
}
