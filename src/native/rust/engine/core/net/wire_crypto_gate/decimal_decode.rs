//! Decimal fields of the relay's permits: digits only, no leading zero before another digit, within u64.

/// Reads the decimal number at the start of `s` (C's wcg_decimal): the digits used, 0 for none, a leading zero
/// followed by a digit, or a value past u64. `out` is set only when digits were used.
pub fn decode_decimal(s: &[u8], out: &mut u64) -> usize {
    let mut i = 0;
    let mut value = 0u64;
    while i < s.len() && s[i].is_ascii_digit() {
        let digit = u64::from(s[i] - b'0');
        if (i != 0 && s[0] == b'0') || value > (u64::MAX - digit) / 10 {
            return 0;
        }
        value = value * 10 + digit;
        i += 1;
    }
    if i != 0 {
        *out = value;
    }
    i
}
