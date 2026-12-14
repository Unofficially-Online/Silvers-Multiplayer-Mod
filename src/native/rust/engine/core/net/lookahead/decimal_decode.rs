//! The canonical decimal of the wire texts (no sign, no leading zero), shared with adaptive.h and peer.h.

/// Reads the decimal at the start of `text`: the digits used, or 0 (none, a leading zero, or past u64). `value` is
/// written only when digits were used.
pub fn decode_decimal(text: &[u8], value: &mut u64) -> usize {
    let mut i = 0;
    let mut number: u64 = 0;
    while i < text.len() && text[i].is_ascii_digit() {
        let digit = u64::from(text[i] - b'0');
        if (i != 0 && text[0] == b'0') || number > (u64::MAX - digit) / 10 {
            return 0;
        }
        number = number * 10 + digit;
        i += 1;
    }
    if i != 0 {
        *value = number;
    }
    i
}
