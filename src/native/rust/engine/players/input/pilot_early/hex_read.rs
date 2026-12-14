//! Lower-case hex text to bytes (C's pearly_hex, pearly_unhex; pilot_fresh reads with it too).

/// One lower-case hex digit's value.
fn digit(c: u8) -> Option<u8> {
    match c {
        b'0'..=b'9' => Some(c - b'0'),
        b'a'..=b'f' => Some(c - b'a' + 10),
        _ => None,
    }
}

/// The digit pairs of `text` into `out` in order; their count, None for an odd length, more pairs than `out`
/// holds or a byte that is no digit (the bytes before it written, as C).
pub fn unhex(text: &[u8], out: &mut [u8]) -> Option<usize> {
    if !text.len().is_multiple_of(2) || text.len() / 2 > out.len() {
        return None;
    }
    for (i, pair) in text.chunks_exact(2).enumerate() {
        out[i] = digit(pair[0])? << 4 | digit(pair[1])?;
    }
    Some(text.len() / 2)
}
