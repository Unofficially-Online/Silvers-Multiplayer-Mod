//! Byte layouts every wire crypto message shares: little-endian words and the 16-byte domain names.

/// Writes `value` little-endian into `out[0..8]` (C's wc_le64).
pub fn write_le64(out: &mut [u8], value: u64) {
    out[..8].copy_from_slice(&value.to_le_bytes());
}

/// Writes `name` zero-padded into `out[0..16]`, at most 16 bytes of it (C's wc_domain).
pub fn write_domain(out: &mut [u8], name: &[u8]) {
    out[..16].fill(0);
    let n = name.len().min(16);
    out[..n].copy_from_slice(&name[..n]);
}

/// Writes a 16-bit length little-endian into `out[0..2]` (C's two `(uint8_t)` stores).
pub fn write_le16(out: &mut [u8], value: usize) {
    out[0] = value as u8;
    out[1] = (value >> 8) as u8;
}
