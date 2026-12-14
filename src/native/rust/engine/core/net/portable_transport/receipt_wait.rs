//! A normal stop needs proof of restoration and an acknowledged final receipt.
use core::ffi::CStr;
use x4::{CText, os};

use super::c_api as c;
use super::datagrams_send::receive;
use super::types::{CLOSED, FAILED, INVALID, STOP, STOP_NORMAL, WAIT_MS};

/// A normal receipt accounts for the initial frame as well as every permitted tick.
fn complete() -> bool {
    c::completed() == u64::from(c::limit())
        && c::calls() == i64::from(c::limit()) + 1
        && c::returns() == c::calls()
        && c::frame_count() == c::limit() as i32 + 1
        && c::terminal_restored.get() != 0
        && c::failures() == 0
        && c::reason() == STOP_NORMAL
}

/// Send the same DONE for up to five seconds without changing its call counts.
fn acknowledged(packet: &[u8]) -> bool {
    let start = os::tick_count64();
    let mut last = 0;
    while os::tick_count64().wrapping_sub(start) < 5000 {
        let now = os::tick_count64();
        if last == 0 || now.wrapping_sub(last) >= WAIT_MS {
            if !c::send(packet) {
                return false;
            }
            last = now;
        }
        match receive(None) {
            Ok(Some(CLOSED)) => return true,
            Ok(Some(FAILED | INVALID)) | Err(()) => return false,
            _ => {}
        }
    }
    false
}

/// Peer failure gets one unacknowledged receipt and skips the normal completion checks.
fn exchange(stop_kind: u32) -> Result<&'static CStr, &'static CStr> {
    if stop_kind == STOP as u32 && !complete() {
        return Err(c"terminal_receipt_failed");
    }
    let mut packet = [0; 256];
    let length = c::done(&mut packet);
    if length == 0 {
        return Err(c"terminal_counts");
    }
    let receipt = &packet[..length];
    if stop_kind == FAILED as u32 {
        c::send(receipt);
        return Ok(c"peer_failed");
    }
    c::stage(CText::of(c"terminal_wait"));
    if !acknowledged(receipt) {
        return Err(c"terminal_not_acknowledged");
    }
    c::closed.set(1);
    Ok(c"closed")
}

/// The connection closes while the gate can still see that terminal draining is active.
pub fn terminal(stop_kind: u32) {
    let restored = c::restored() != 0
        && c::dt_restored() != 0
        && c::dt_installed() == 0
        && c::installed() == 0
        && c::identity_installed() == 0;
    c::terminal_restored.set(u32::from(restored));
    match exchange(stop_kind) {
        Ok(stage) => c::stage(CText::of(stage)),
        Err(stage) => {
            c::stage(CText::of(stage));
            c::count_failure();
        }
    }
    c::close_connection();
    c::draining.set(0);
}
