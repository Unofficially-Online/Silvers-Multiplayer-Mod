//! A relayed call queued for the probe (ux_capture; the UI thread): dropped and counted when it cannot be
//! carried or the queue is full.
use x4::Address;

use super::captures_encode::encode;
use super::state::{STATE, bump};
use super::types::{QUEUE, RECORD};

/// Queues the record of a call of hooked export `index` from the handler's `frame`.
pub fn write_capture(index: u32, frame: Address) {
    let mut bytes = [0u8; RECORD];
    let n = encode(index, frame, &mut bytes);
    if n == 0 {
        return;
    }
    let tail = STATE.queue_tail.get();
    if tail.wrapping_sub(STATE.queue_head.get()) >= QUEUE as u32 {
        bump(&STATE.queue_full);
        return;
    }
    let at = (tail % QUEUE as u32) as usize;
    let mut capture = STATE.queue.at(at);
    capture.length = n as u16;
    capture.bytes[..n as usize].copy_from_slice(&bytes[..n as usize]);
    STATE.queue.set_at(at, capture);
    STATE.queue_tail.set(tail.wrapping_add(1));
    bump(&STATE.captured);
}
