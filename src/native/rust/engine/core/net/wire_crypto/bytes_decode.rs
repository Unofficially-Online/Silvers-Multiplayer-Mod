//! Byte layouts read back: little-endian words, lowercase hex, all-zero checks.

/// The little-endian word at `bytes[0..8]` (C's wc_get64).
pub fn read_le64(bytes: &[u8]) -> u64 {
    let mut word = [0u8; 8];
    word.copy_from_slice(&bytes[..8]);
    u64::from_le_bytes(word)
}

/// The value of a lowercase hex character, or -1 (C's wc_hex_value).
pub fn hex_value(c: u8) -> i32 {
    match c {
        b'0'..=b'9' => i32::from(c - b'0'),
        b'a'..=b'f' => i32::from(c - b'a') + 10,
        _ => -1,
    }
}

// Indexing `out` is meant: a too-short `out` faults at the byte C would write.
#[allow(clippy::needless_range_loop)]
/// `out[0..n]` from exactly 2n lowercase hex characters of `hex` (C's wc_unhex): false at the first bad pair, with
/// the bytes before it already written. `hex` may end early (a C string's 0): a missing character is that 0.
pub fn unhex(out: &mut [u8], hex: &[u8], n: usize) -> bool {
    let at = |i: usize| hex.get(i).copied().unwrap_or(0);
    for i in 0..n {
        let a = hex_value(at(2 * i));
        let b = if a < 0 { -1 } else { hex_value(at(2 * i + 1)) };
        if a < 0 || b < 0 {
            return false;
        }
        out[i] = (a << 4 | b) as u8;
    }
    true
}

/// True when every byte is 0; true for none (C's wc_zero).
pub fn is_zero(bytes: &[u8]) -> bool {
    bytes.iter().fold(0u8, |a, &b| a | b) == 0
}
