//! The BODY text: literals, lower-case hex words and one signed decimal, as C's snprintf and hex_words wrote them.

/// A text being written into the caller's buffer, kept ended by a zero byte after every character.
pub struct Text<'a> {
    /// The buffer (the caller's `char out[1024]`).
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

    /// Adds every word as eight lower-case hex digits (C's hex_words).
    pub fn words(&mut self, words: &[u32]) {
        for &word in words {
            self.hex(u64::from(word), 8);
        }
    }

    /// Adds `value` in decimal with a leading minus when negative (C's `%lld`).
    pub fn decimal(&mut self, value: i64) {
        if value < 0 {
            self.push(b'-');
        }
        let mut digits = [0u8; 20];
        let mut count = 0;
        let mut rest = value.unsigned_abs();
        loop {
            digits[count] = b'0' + (rest % 10) as u8;
            count += 1;
            rest /= 10;
            if rest == 0 {
                break;
            }
        }
        for i in (0..count).rev() {
            self.push(digits[i]);
        }
    }

    /// Adds one character and the zero byte after it (the text is at most about 640 characters of 1024).
    fn push(&mut self, byte: u8) {
        if self.length + 1 < self.out.len() {
            self.out[self.length] = byte;
            self.out[self.length + 1] = 0;
        }
        self.length += 1;
    }
}
