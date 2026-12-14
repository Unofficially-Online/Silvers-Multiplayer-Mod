//! Keep a single immutable proposal through resends and run the original frame exactly once.
use core::ffi::CStr;
use x4::{CText, os};

use super::c_api::{self as c, Frame};
use super::datagrams_send::receive;
use super::permit_accept::{accept, fail, held};
use super::receipt_wait::terminal;
use super::types::{FAILED, GO, IGNORE, PACKET_BYTES, STOP, STOP_FAILURE, STOP_NORMAL, WAIT_MS};

/// Check local clocks every poll, but re-encode the entire frame only before sending.
fn poll(tick: u32, frame: Frame, hello: &[u8], packet: &[u8]) -> Result<u32, &'static CStr> {
    let start = os::tick_count64();
    let mut last = 0;
    while c::active_atomic() != 0 {
        let now = os::tick_count64();
        if !frame.current(tick) {
            return Err(c"held_local_guard_changed");
        }
        if c::closed_window() != 0 {
            return Err(c"window_closed");
        }
        let timeout = if tick == 0 { c::startup_ms.get() } else { c::timeout() };
        if now.wrapping_sub(start) > u64::from(timeout) {
            return Err(c"peer_timeout");
        }
        if last == 0 || now.wrapping_sub(last) >= WAIT_MS {
            if !held(tick, frame) {
                return Err(c"held_native_state_changed");
            }
            if !c::send(hello) || !c::send(packet) {
                return Err(c"send_failed");
            }
            last = now;
            c::count_wait();
        }
        match receive(Some(tick)) {
            Ok(None | Some(IGNORE)) => continue,
            Ok(Some(result @ (GO | STOP | FAILED))) => return grant(tick, frame, result),
            Ok(Some(_)) => return Err(c"invalid_permit"),
            Err(()) => return Err(c"receive_failed"),
        }
    }
    Ok(0)
}

/// A lost race with local cancellation does not count as a failed permit.
fn grant(tick: u32, frame: Frame, result: i32) -> Result<u32, &'static CStr> {
    let accepted = accept(tick, result, frame);
    if accepted < 0 {
        return Err(c"state_changed_at_permit");
    }
    if accepted == 0 || result == GO {
        return Ok(0);
    }
    if result == FAILED {
        c::stage(CText::of(c"peer_failed"));
        c::count_failure();
    }
    c::finish(if result == STOP { STOP_NORMAL } else { STOP_FAILURE });
    Ok(result as u32)
}

/// Build STATE before HELLO and publish the diagnostic only when both encoders succeeded.
fn wait(frame: Frame) -> Result<u32, &'static CStr> {
    let tick = c::completed() as u32;
    let mut diagnostic = [0; 65];
    if tick > c::limit() || c::frame_count() != tick as i32 + 1 || !c::hash_frame(tick, &mut diagnostic) {
        return Err(c"frame_unavailable");
    }
    let mut packet = [0; PACKET_BYTES];
    let length = c::state(&mut packet, tick, &diagnostic);
    let mut hello = [0; 512];
    let hello_length = c::hello(&mut hello);
    if length == 0 || hello_length == 0 {
        return Err(c"packet_encoding");
    }
    c::publish_tick();
    c::publish_digest(&diagnostic);
    c::stage(CText::of(c"waiting"));
    poll(tick, frame, &hello[..hello_length], &packet[..length])
}

/// Finish the frame first, then drain only when a terminal result claimed the stop.
pub fn tick(frame: Frame, original: impl FnOnce()) {
    let stop_kind = wait(frame).unwrap_or_else(|stage| {
        fail(CText::of(stage));
        0
    });
    original();
    if c::draining.get() != 0 {
        terminal(stop_kind);
    }
}
