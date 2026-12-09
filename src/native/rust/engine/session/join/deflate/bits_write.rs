//! The bit writer: room in the output, bits least significant first, the flush to a byte.
use super::c_api::{buffer_grow, put_bytes};
use super::types::Out;

/// Room for `more` bytes (and 16 spare) in `out`, the buffer grown by doubling from 64 KiB; false once a growth
/// failed (C's gzd_reserve).
pub fn reserve(out: &mut Out, more: usize) -> bool {
    if out.failed != 0 {
        return false;
    }
    let wanted = out.size.wrapping_add(more).wrapping_add(16);
    if wanted <= out.cap {
        return true;
    }
    let mut cap = if out.cap != 0 { out.cap } else { 65536 };
    while cap < wanted {
        cap = cap.wrapping_mul(2);
    }
    if !buffer_grow(out, cap) {
        out.failed = 1;
        return false;
    }
    true
}

/// `count` (at most 32) bits of `value` after the pending ones; a full word goes out (C's gzd_bits; the caller
/// reserved room).
pub fn write_bits(out: &mut Out, value: u32, count: u32) {
    out.bits |= u64::from(value) << out.nbits;
    out.nbits += count;
    if out.nbits >= 32 {
        let word = out.bits as u32;
        put_bytes(out, &word.to_le_bytes());
        out.bits >>= 32;
        out.nbits -= 32;
    }
}

/// The pending bits out to the next byte boundary (C's gzd_align).
pub fn write_align(out: &mut Out) {
    while out.nbits != 0 {
        let byte = out.bits as u8;
        put_bytes(out, &[byte]);
        out.bits >>= 8;
        out.nbits = out.nbits.saturating_sub(8);
    }
    out.bits = 0;
}
