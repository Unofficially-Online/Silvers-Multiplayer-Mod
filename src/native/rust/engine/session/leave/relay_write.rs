//! The relay told: NGLEAVE when the gate stops, NGBUSY while a step runs long (leave_tell, leave_busy_tell).
use x4::{Ordering, Row};

use super::c_api::{
    is_main_thread, own_slot, relay_plain_send, relay_ready, session_playing, session_token, wire_sealed,
    wire_send,
};
use super::state::STATE;
use super::types::{COPIES, TEXT_BYTES};

/// NGLEAVE|1|<token>|<slot>|<reason>, COPIES times, once per process; finish() on any thread with the gate still
/// active, and the shutdown's wait (leave_tell).
pub fn tell(reason: u32) {
    if !session_playing() || !relay_ready() {
        return;
    }
    if wire_sealed() && !is_main_thread() {
        return; // the seal's counter is the main thread's
    }
    if STATE.told.swap(1, Ordering::SeqCst) != 0 {
        return;
    }
    let mut text = [0u8; TEXT_BYTES];
    let mut row = Row::begin(&mut text);
    row.append_text("NGLEAVE|1|").append_ctext(session_token()).append_text("|");
    row.append_uint(own_slot()).append_text("|").append_uint(reason);
    let n = row.length();
    if n <= 0 || n as usize >= TEXT_BYTES {
        return;
    }
    for _ in 0..COPIES {
        wire_send(&text[..n as usize]);
    }
}

/// NGBUSY|1|<token>|<slot>|<tick>|<ms> on the unsealed wire while the gate has not left, so the relay holds this
/// slot past its stall drop; true when sent (leave_busy_tell; the step watch's thread).
pub fn tell_busy(tick: u64, ms: u64) -> bool {
    if !session_playing() || !relay_ready() {
        return false;
    }
    if wire_sealed()
        || STATE.told.compare_exchange(0, 0, Ordering::SeqCst, Ordering::SeqCst).unwrap_or_else(|v| v) != 0
    {
        return false;
    }
    let mut text = [0u8; TEXT_BYTES];
    let mut row = Row::begin(&mut text);
    row.append_text("NGBUSY|1|").append_ctext(session_token()).append_text("|");
    row.append_uint(own_slot()).append_text("|").append_u64(tick).append_text("|").append_u64(ms);
    let n = row.length();
    if n <= 0 || n as usize >= TEXT_BYTES || relay_plain_send(&text, n) != n {
        return false;
    }
    STATE.busy_sent.fetch_add(1, Ordering::SeqCst);
    true
}
