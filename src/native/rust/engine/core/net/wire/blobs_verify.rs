//! The text checks of the wire: lowercase hex, a blob's length, a protocol-2 command.
use super::types::{BLOB_HEX_MAX, COMMAND_HEX};

/// True for a byte of lowercase hex, '0'..='9' or 'a'..='f' (a byte of 0x80 and up fails, as C's signed char does).
pub fn is_hex_digit(byte: u8) -> bool {
    byte.is_ascii_digit() || (b'a'..=b'f').contains(&byte)
}

/// True when a blob of `length` hex characters is whole bytes within the limit: at most 480, even.
pub fn is_blob_length(length: usize) -> bool {
    length <= BLOB_HEX_MAX as usize && length.is_multiple_of(2)
}

/// True when every byte is lowercase hex; stops at the first other byte, as C's loop.
pub fn is_hex(bytes: &[u8]) -> bool {
    bytes.iter().all(|&byte| is_hex_digit(byte))
}

/// True when `text` (a C string's bytes before its 0, read at most 9 far) is exactly 8 lowercase hex characters.
pub fn is_command(text: &[u8]) -> bool {
    text.len() == COMMAND_HEX && is_hex(text)
}
