//! MoveWorker's completion report. The wire carries the low word followed by 128 completion bits.
use super::types::{AGREED, REPORT_BITS, REPORT_BYTES};
use super::{c_api as c, order_compute};

/// Only an installed agreed-mode instance with an initialized lock can use the wire.
pub fn enabled() -> bool {
    c::mode() == AGREED && c::installed() != 0 && c::lock_ready() != 0
}

/// Advance over completed requests and mark the following indices while holding the module lock.
fn collect() -> Option<[u8; REPORT_BYTES]> {
    let shown = c::shown_index();
    let next = c::next_index.get();
    if shown >= next {
        return None;
    }
    let mut first = c::local_w.get();
    if first < shown {
        first = shown;
        c::local_w.set(first);
    }
    while first < next && order_compute::done(first) {
        first += 1;
        c::local_w.set(first);
    }
    let mut bytes = [0; REPORT_BYTES];
    bytes[..4].copy_from_slice(&(first as u32).to_le_bytes());
    for bit in 0..REPORT_BITS {
        let index = first.wrapping_add(1 + bit as u64);
        if index >= next {
            break;
        }
        if order_compute::done(index) {
            bytes[4 + bit / 8] |= 1 << (bit % 8);
        }
    }
    Some(bytes)
}

/// Reject a short buffer before touching the report cursor. Emit lowercase hexadecimal after unlocking.
pub fn report(out: &mut [u8]) -> i32 {
    if !enabled() || out.len() <= 2 * REPORT_BYTES {
        return 0;
    }
    c::enter();
    let result = collect();
    c::leave();
    let Some(bytes) = result else {
        return 0;
    };
    let digits = b"0123456789abcdef";
    for (pair, byte) in out.chunks_exact_mut(2).zip(bytes) {
        pair[0] = digits[usize::from(byte >> 4)];
        pair[1] = digits[usize::from(byte & 15)];
    }
    out[2 * REPORT_BYTES] = 0;
    (2 * REPORT_BYTES) as i32
}
