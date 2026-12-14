//! The shield's census text: literals and fixed-width lower-case hex, as C's snprintf wrote them.

/// A text being written into the caller's buffer, kept ended by a zero byte after every character.
pub struct Text<'a> {
    /// The buffer (the caller's `char out[192]`).
    out: &'a mut [u8],
    /// Characters written so far.
    length: usize,
}

impl<'a> Text<'a> {
    /// An empty text in `out`.
    pub fn new(out: &'a mut [u8]) -> Self {
        Text { out, length: 0 }
    }

    /// Adds the characters of a literal.
    pub fn label(&mut self, label: &str) {
        for byte in label.bytes() {
            self.push(byte);
        }
    }

    /// Adds `value` as `digits` lower-case hex digits (C's `%0<digits>x` / `%0<digits>llx`).
    pub fn hex(&mut self, value: u64, digits: usize) {
        for place in (0..digits).rev() {
            let nibble = ((value >> (place * 4)) & 0xf) as u8;
            self.push(if nibble < 10 { b'0' + nibble } else { b'a' + nibble - 10 });
        }
    }

    /// Adds one character and the zero byte after it (the text is 121 characters of 192).
    fn push(&mut self, byte: u8) {
        if self.length + 1 < self.out.len() {
            self.out[self.length] = byte;
            self.out[self.length + 1] = 0;
        }
        self.length += 1;
    }
}
