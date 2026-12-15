//! The render probe reads comma-separated lower-case hexadecimal words without leading zeros.

/// Write one complete token at a time. On failure the preceding tokens stay intact without a terminator.
pub fn format(words: &[u32], out: &mut [u8]) -> Option<usize> {
    let capacity = out.len().checked_sub(1)?;
    let mut used = 0;
    for &value in words {
        let mut digits = [0u8; 8];
        let mut first = digits.len();
        let mut remaining = value;
        loop {
            first -= 1;
            digits[first] = b"0123456789abcdef"[(remaining & 15) as usize];
            remaining >>= 4;
            if remaining == 0 {
                break;
            }
        }
        let token = &digits[first..];
        let next = used + usize::from(used != 0) + token.len();
        if next > capacity {
            return None;
        }
        if used != 0 {
            out[used] = b',';
            used += 1;
        }
        out[used..next].copy_from_slice(token);
        used = next;
    }
    out[used] = 0;
    Some(used)
}
