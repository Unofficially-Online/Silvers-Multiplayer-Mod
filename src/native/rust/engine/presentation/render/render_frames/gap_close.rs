//! The dt word of one render-only FrameTick, closing the gap before a step and the restore at the stop (C's
//! rf_dt_zero_set, rf_dt_back, rf_close_gap, rf_restore).
use x4::data::frame_tick;
use x4::{Address, CText, image};

use super::c_api;
use super::failure_note::fail;
use super::passes_hold;
use super::state::STATE;
use super::table_mask;

/// FrameTick's dt word (g_movieCaptureFrameTime with the gate's patch).
fn dt_word() -> Address {
    image::address(frame_tick::global::MOVIE_CAPTURE_FRAME_TIME.rva)
}

/// 0.0's bits.
const ZERO_BITS: u64 = 0;

/// The fixed dt to 0.0 for this FrameTick (CAS); a failure when the word did not hold the fixed dt.
pub fn dt_zero_set() -> bool {
    let fixed = c_api::fixed_dt_bits();
    if dt_word().compare_exchange_u64(fixed, ZERO_BITS) != fixed {
        return fail(CText::of(c"dt_word"));
    }
    STATE.dt_zero.set(1);
    true
}

/// The fixed dt back (CAS) when we set 0.0; a failure when the word no longer held 0.0.
pub fn dt_back() -> bool {
    if STATE.dt_zero.get() == 0 {
        return true;
    }
    if dt_word().compare_exchange_u64(ZERO_BITS, c_api::fixed_dt_bits()) != ZERO_BITS {
        return fail(CText::of(c"dt_word_back"));
    }
    STATE.dt_zero.set(0);
    true
}

/// Closes the gap before a step (the MoveWorker joined): the holds back, then the table.
pub fn close() -> bool {
    if STATE.gap.get() == 0 {
        return true;
    }
    // The waiting HUD (presentation/ui/stall_ui.h, C only).
    c_api::stall_end_gap();
    let ok = passes_hold::release(true) && table_mask::restore();
    if !ok {
        return fail(CText::of(c"restore"));
    }
    STATE.gap.set(0);
    STATE.stage.set(CText::of(c"step"));
    true
}

/// finish(): everything back, whatever thread stops (a foreign value is never overwritten).
pub fn restore() {
    c_api::stall_unlisten();
    c_api::frame_open_swap(0);
    let mut ok = dt_back();
    if !passes_hold::release(false) {
        ok = false;
    }
    if !table_mask::restore() {
        ok = false;
    }
    STATE.gap.set(0);
    STATE.restored.set(i32::from(ok));
    if STATE.fps.get() != 0 && !STATE.stage.get().is(c"failed") {
        STATE.stage.set(CText::of(c"stopped"));
    }
}
