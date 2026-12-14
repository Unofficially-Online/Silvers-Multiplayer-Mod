//! The oldest captured call for the probe (ux_take; the UI thread): its record as lowercase hex.

use super::state::STATE;
use super::types::QUEUE;

/// Lowercase hex digits.
const HEX: &[u8; 16] = b"0123456789abcdef";

/// The oldest captured call as lowercase hex (index then arguments) in `out`, NUL-terminated; its length, 0 when
/// none waits or it does not fit (2n + 1 > out's bytes: then it stays queued).
pub fn read_capture(out: &mut [u8]) -> i32 {
    let head = STATE.queue_head.get();
    if head == STATE.queue_tail.get() {
        return 0;
    }
    let capture = STATE.queue.at((head % QUEUE as u32) as usize);
    let length = usize::from(capture.length);
    if length * 2 + 1 > out.len() {
        return 0;
    }
    // C's snprintf("%02x") per byte: two digits and a NUL the next byte's digits overwrite
    for (i, &byte) in capture.bytes[..length].iter().enumerate() {
        out[2 * i] = HEX[usize::from(byte >> 4)];
        out[2 * i + 1] = HEX[usize::from(byte & 15)];
    }
    out[2 * length] = 0;
    STATE.queue_head.set(head.wrapping_add(1));
    (length * 2) as i32
}
