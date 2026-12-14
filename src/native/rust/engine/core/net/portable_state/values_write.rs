//! Chunk-at-a-time writes preserve the exact prefix left when the next value will not fit.
use super::types::{Bank, NAME_SIZE};

/// An all-ones exponent includes both infinities and all NaNs.
pub fn finite32(bits: u32) -> bool {
    bits & 0x7f80_0000 != 0x7f80_0000
}

/// Negative zero is valid even for the game clock and hull.
pub fn finite64(bits: u64, nonnegative: bool) -> bool {
    let exponent = 0x7ff0_0000_0000_0000;
    bits & exponent != exponent && (!nonnegative || bits <= 1_u64 << 63)
}

/// Temporary view of a caller's partially written frame.
pub struct Writer<'a> {
    /// Complete output buffer.
    pub bytes: &'a mut [u8],
    /// C checks capacity even when the caller did not supply a data pointer.
    pub capacity: usize,
    /// Append position within that buffer.
    pub length: usize,
    /// Further appends have no effect once this is true.
    pub failed: bool,
}

impl<'a> Writer<'a> {
    /// A fresh frame or row starts at byte zero.
    pub fn new(bytes: &'a mut [u8]) -> Self {
        Self { capacity: bytes.len(), bytes, length: 0, failed: false }
    }

    /// Check length before subtraction in case a caller supplied a corrupt writer.
    pub fn room(&self, size: usize) -> bool {
        !self.failed && self.length <= self.capacity && size <= self.capacity - self.length
    }

    /// Either the whole chunk is appended or the cursor stays at the last good byte.
    pub fn append(&mut self, data: &[u8]) {
        if !self.room(data.len()) {
            self.failed = true;
            return;
        }
        if data.is_empty() {
            return;
        }
        assert!(!self.bytes.is_empty(), "portable writer data");
        let end = self.length + data.len();
        self.bytes[self.length..end].copy_from_slice(data);
        self.length = end;
    }

    /// Select the low bytes of one little-endian word.
    pub fn integer(&mut self, value: u64, size: usize) {
        if let Some(bytes) = value.to_le_bytes().get(..size) {
            self.append(bytes);
        } else {
            self.failed = true;
        }
    }

    /// Read a lower-case identifier through the first bad character or its terminator.
    pub fn identifier(&mut self, byte: impl Fn(usize) -> u8) {
        let mut name = [0; NAME_SIZE];
        for i in 0..NAME_SIZE {
            let ch = byte(i);
            if ch == 0 && i > 0 {
                self.integer(i as u64, 1);
                self.append(&name[..i]);
                return;
            }
            if !ch.is_ascii_lowercase() && (i == 0 || !(ch.is_ascii_digit() || ch == b'_')) {
                break;
            }
            name[i] = ch;
        }
        self.failed = true;
    }

    /// A bad transform leaves the preceding words in the output and omits both references.
    pub fn bank(&mut self, bank: &Bank) {
        for &word in &bank.transform {
            if !finite32(word) {
                self.failed = true;
                return;
            }
            self.integer(u64::from(word), 4);
        }
        for &id in &bank.refs {
            self.integer(id, 8);
        }
    }

    /// A failed encoder never publishes a partial length.
    pub fn finish(self) -> usize {
        if self.failed { 0 } else { self.length }
    }
}
