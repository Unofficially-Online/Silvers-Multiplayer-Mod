//! The shift byte: written before each pass (C's gturn_write, gturn_frame), owned (gturn_owned), shown to the
//! gate's copy helpers as X4's (gturn_overlaps, gturn_unpatch_copy), put back at the stop (gturn_restore) and
//! armed (gturn_arm).
use x4::Ordering::SeqCst;
use x4::data::gravidar;
use x4::{Address, image, os, patch, pin_ok};

use super::c_api;
use super::state::STATE;
use super::types::{
    DIVISOR_FORTIETH, DIVISOR_TWENTIETH, DIVISOR_X4, IMMEDIATE_AT, SHIFT_FORTIETH, SHIFT_ORIGINAL,
    SHIFT_TWENTIETH, SHIFT_X4,
};

/// The shift's immediate byte in the running image (C's X4P(GTURN_SHIFT) + 3).
fn shift_address() -> Address {
    image::address(gravidar::proposed::site::RUN_TURN_SHIFT_SITE.rva).offset(IMMEDIATE_AT)
}

/// The shift byte to `shift` when it is not that already: refused when the byte is not the one we left or the
/// page cannot be made writable; true when the old protection came back and the code cache was flushed.
fn shift_write(shift: u8) -> bool {
    let at = shift_address();
    if shift == STATE.now.get() {
        return true;
    }
    if at.load_plain::<u8>() != STATE.now.get() {
        return false;
    }
    let Some(old) = patch::protect_code(at, 1, patch::PAGE_EXECUTE_READWRITE) else {
        return false;
    };
    STATE.any.swap(1, SeqCst);
    at.store_plain::<u8>(shift);
    STATE.now.set(shift);
    STATE.writes.bump();
    // The flush follows only a protection put back (C's `VirtualProtect(..) && FlushInstructionCache(..)`).
    let ok = patch::protect_code(at, 1, old).is_some() && {
        patch::flush_code(at, 1);
        true
    };
    if shift == SHIFT_X4 {
        STATE.any.swap(0, SeqCst);
    }
    ok
}

/// The shift that makes X4's division `divisor` (X4's own for any other).
fn shift_of(divisor: u32) -> u8 {
    if divisor == DIVISOR_FORTIETH {
        SHIFT_FORTIETH
    } else if divisor == DIVISOR_TWENTIETH {
        SHIFT_TWENTIETH
    } else {
        SHIFT_X4
    }
}

/// ai_sched_frame, the worker idle and its cursor checked: the divisor of the pass about to be kicked written
/// and handed to the round robin (C's gturn_frame); false when the byte could not be written.
pub fn frame() -> bool {
    let armed = STATE.divisor.get();
    if armed == 0 {
        return true;
    }
    let every = STATE.every.get();
    let odd_period = every != 0 && (c_api::stats_issued() / u64::from(every)) & 1 != 0;
    let divisor = if odd_period { DIVISOR_X4 } else { armed };
    if !shift_write(shift_of(divisor)) {
        return false;
    }
    c_api::schedule_divisor_set(u64::from(divisor));
    true
}

/// Every gate tick: the byte is ours (or the turn is not armed) (C's gturn_owned).
pub fn owned() -> bool {
    STATE.divisor.get() == 0 || shift_address().load_plain::<u8>() == STATE.now.get()
}

/// `bytes` bytes at `source` cover the shift byte while a shift other than X4's is in the code (C's
/// gturn_overlaps).
pub fn overlaps(source: usize, bytes: usize) -> bool {
    if STATE.any.load(SeqCst) == 0 || image::base().is_null() || source == 0 || bytes == 0 {
        return false;
    }
    let at = shift_address().value();
    source <= at && source.wrapping_add(bytes) > at
}

/// X4's shift put into a copy of the bytes read at `source` that covers the shift byte (C's
/// gturn_unpatch_copy after its overlap check).
pub fn unpatch_copy(source: usize, copy: &mut [u8]) {
    let byte = &mut copy[shift_address().value() - source];
    if *byte == SHIFT_TWENTIETH || *byte == SHIFT_FORTIETH {
        *byte = SHIFT_X4;
    }
}

/// At the stop (gravidar_players' restore): X4's shift back and the round robin's model X4's again (C's
/// gturn_restore).
pub fn restore() {
    if STATE.divisor.get() == 0 {
        return;
    }
    shift_write(SHIFT_X4);
    c_api::schedule_turn_clear();
    c_api::schedule_divisor_set(u64::from(DIVISOR_X4));
    STATE.divisor.set(0);
}

/// gate.gravidar_turn(divisor[, N]) on the UI thread before the first admitted frame: Run pinned and the site
/// X4's, then the turn armed (C's gturn_arm); armed already: whether it is armed alike.
pub fn arm(divisor: u32, every: u32) -> bool {
    if STATE.divisor.get() != 0 {
        return c_api::stats_active() != 0 && STATE.divisor.get() == divisor && STATE.every.get() == every;
    }
    if (divisor != DIVISOR_TWENTIETH && divisor != DIVISOR_FORTIETH)
        || c_api::stats_active() == 0
        || c_api::stats_issued() != 0
        || os::thread_id() != c_api::ui_thread()
        || STATE.now.get() != SHIFT_X4
    {
        return false;
    }
    if !pin_ok(&gravidar::proposed::pin::RUN_WHOLE)
        || !image::bytes_are(gravidar::proposed::site::RUN_TURN_SHIFT_SITE.rva, &SHIFT_ORIGINAL)
    {
        return false;
    }
    STATE.every.set(every);
    STATE.divisor.set(divisor);
    c_api::schedule_turn_set();
    true
}
