//! Encode one v1 pilot proposal and the lowercase hex used for proposals and diagnostics.
use super::types::{Packet, Record, VERSION};

/// Keep the caller's rounding mode and the single-precision multiply used on capture.
pub fn quantize(value: f32) -> i16 {
    x4::math::lrintf(value.clamp(-1.0, 1.0) * 32767.0) as i16
}

/// Write all seven signed axes into the cleared packet, leaving its spare byte zero.
pub fn encode(record: &Record, out: &mut Packet) {
    out[0] = VERSION;
    out[1] = record.mode;
    out[2..4].copy_from_slice(&record.capture16.to_le_bytes());
    for (pair, q) in out[4..18].chunks_exact_mut(2).zip(record.q) {
        pair.copy_from_slice(&q.to_le_bytes());
    }
    out[18] = record.buttons;
    out[20..].copy_from_slice(&record.target.to_le_bytes());
}

/// Encode an arbitrary byte span and write the terminator even when empty.
pub fn hex(input: &[u8], out: &mut [u8]) {
    const DIGITS: &[u8; 16] = b"0123456789abcdef";
    for (pair, &byte) in out.chunks_exact_mut(2).zip(input) {
        pair[0] = DIGITS[usize::from(byte >> 4)];
        pair[1] = DIGITS[usize::from(byte & 15)];
    }
    out[2 * input.len()] = 0;
}
