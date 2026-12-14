//! Words as hex text for status rows: each 32-bit word as 8 lowercase digits, without a format call per word.
/// The hex digits, lowercase.
const DIGITS: &[u8; 16] = b"0123456789abcdef";
/// The digits of one word.
const WORD_DIGITS: usize = 8;

/// C's hex_words: the words' digits and a 0 into `out`; their count (0, and an empty text, when they do not
/// fit).
pub fn hex_words(out: &mut [u8], words: &[u32]) -> usize {
    let digits = words.len() * WORD_DIGITS;
    if out.len() < digits + 1 {
        if let Some(first) = out.first_mut() {
            *first = 0;
        }
        return 0;
    }
    for (chunk, &word) in out.chunks_exact_mut(WORD_DIGITS).zip(words) {
        for (j, digit) in chunk.iter_mut().enumerate() {
            *digit = DIGITS[(word >> (28 - 4 * j)) as usize & 15];
        }
    }
    out[digits] = 0;
    digits
}
