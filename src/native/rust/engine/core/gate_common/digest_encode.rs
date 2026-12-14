//! Exact-length lowercase hex and the text of a binary SHA-256 digest.
use crate::core::net::wire::is_hex_digit;

/// Accept exactly the requested number of digits followed by a NUL, including the zero-length case.
pub fn valid(mut bytes: impl Iterator<Item = u8>, length: usize) -> bool {
    (0..length).all(|_| bytes.next().is_some_and(is_hex_digit)) && bytes.next() == Some(0)
}

/// Write each high digit then each low digit, even if a caller passes overlapping buffers.
pub fn encode(read: impl Fn(usize) -> u8, write: impl Fn(usize, u8)) {
    let digits = b"0123456789abcdef";
    for i in 0..32 {
        write(i * 2, digits[usize::from(read(i) >> 4)]);
        write(i * 2 + 1, digits[usize::from(read(i) & 15)]);
    }
    write(64, 0);
}
