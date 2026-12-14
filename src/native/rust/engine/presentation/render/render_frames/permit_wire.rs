//! The step's permit over the wire in use: protocol 5's adaptive permits or the lookahead window (their
//! schedules, epochs and pings stay those modules'), and the step's due time (C's rf_wire_drain,
//! rf_wire_resend, rf_wire_held, rf_wire_take, rf_due).
use core::ffi::c_uint;

use x4::CText;

use super::c_api::{self, Reply};
use super::clock_read::freq;
use super::failure_note::fail;
use super::state::STATE;
use super::types::STOP_REASON;

/// Protocol 5 is on.
fn adaptive() -> bool {
    c_api::protocol5_on() != 0
}

/// Every datagram waiting, into `reply`: 0, else the stop reason.
pub fn drain(reply: Reply) -> c_uint {
    if adaptive() { c_api::adapt_drain(reply) } else { c_api::lookahead_drain(reply) }
}

/// The reports not yet answered, sent again.
pub fn resend(now_ms: u64) {
    if adaptive() {
        c_api::adapt_resend(c_api::completed_tick(), now_ms);
    } else {
        c_api::lookahead_resend(c_api::completed_tick(), now_ms);
    }
}

/// The permit for `tick` is here.
pub fn held(tick: u64) -> bool {
    (if adaptive() { c_api::adapt_held(tick) } else { c_api::lookahead_held(tick) }) != 0
}

/// The step's permit taken: 0, else the stop reason (the adaptive schedule's own 190/191, or ours).
pub fn take(tick: u64) -> c_uint {
    if adaptive() {
        let taken = c_api::adapt_take(tick);
        if taken == 1 {
            if STATE.gap_frames.get() == 0 {
                c_api::count_adapt_ready();
            }
            return 0;
        }
        if taken != 0 {
            return taken - 1;
        }
    } else if c_api::lookahead_take(tick) != 0 {
        if STATE.gap_frames.get() == 0 {
            c_api::count_lookahead_ready();
        }
        return 0;
    }
    fail(CText::of(c"permit"));
    STOP_REASON
}

/// The step's due time: its pace deadline, or now when nothing would hold it.
pub fn due(now: i64) -> i64 {
    if c_api::tick_pace() == 0 {
        return now;
    }
    let deadline = c_api::pace_peek(now, freq(), c_api::tick_hz());
    if deadline != 0 && deadline > now { deadline } else { now }
}
