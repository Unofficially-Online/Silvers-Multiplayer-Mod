//! The records already on the wire (records.h): gate.pilot_pending's text "frame_tick=N capture:apply:hex ..."
//! read with exactly the rules of C's sscanf formats "frame_tick=%llu%n" and " %llu:%llu:%56[0-9a-f]%n".
use super::c_api;
use super::types::{RECORD_BYTES, Record};

/// The C locale's isspace (sscanf's white space).
fn is_space(byte: u8) -> bool {
    matches!(byte, b' ' | b'\t' | b'\n' | 0x0b | 0x0c | b'\r')
}

/// A position in the text, as sscanf moves through it.
struct Scan<'a> {
    /// The text without its NUL.
    text: &'a [u8],
    /// The next byte.
    at: usize,
}

impl Scan<'_> {
    /// The byte at the position (0 at the end, as C's NUL).
    fn peek(&self) -> u8 {
        self.text.get(self.at).copied().unwrap_or(0)
    }

    /// A format's white space: any white space, none included.
    fn skip_space(&mut self) {
        while is_space(self.peek()) {
            self.at += 1;
        }
    }

    /// A format's literal text: these bytes exactly.
    fn literal(&mut self, expected: &[u8]) -> bool {
        for &byte in expected {
            if self.peek() != byte {
                return false;
            }
            self.at += 1;
        }
        true
    }

    /// %llu: white space, an optional sign, one digit at least (strtoull's value: a minus negates modulo 2^64, an
    /// overflow is ULLONG_MAX).
    fn number(&mut self) -> Option<u64> {
        self.skip_space();
        let negative = self.peek() == b'-';
        if negative || self.peek() == b'+' {
            self.at += 1;
        }
        let start = self.at;
        let mut value: u64 = 0;
        let mut overflow = false;
        while self.peek().is_ascii_digit() {
            let digit = u64::from(self.peek() - b'0');
            match value.checked_mul(10).and_then(|v| v.checked_add(digit)) {
                Some(v) => value = v,
                None => overflow = true,
            }
            self.at += 1;
        }
        if self.at == start {
            return None;
        }
        Some(if overflow {
            u64::MAX
        } else if negative {
            value.wrapping_neg()
        } else {
            value
        })
    }

    /// %56[0-9a-f] into a NUL-terminated buffer: 1 to 56 such bytes; their count.
    fn hex(&mut self, out: &mut [u8; 2 * RECORD_BYTES + 1]) -> Option<usize> {
        let mut n = 0;
        while n < 2 * RECORD_BYTES && matches!(self.peek(), b'0'..=b'9' | b'a'..=b'f') {
            out[n] = self.peek();
            n += 1;
            self.at += 1;
        }
        out[n] = 0;
        if n == 0 { None } else { Some(n) }
    }
}

/// predict_pending_parse: the records for apply ticks first..first+count-1 into `out`, `present` marking the
/// ones found (all cleared first); false on any malformed or implausible entry (what was stored stays).
pub fn parse(text: Option<&[u8]>, first: u64, out: &mut [Record], present: &mut [u8]) -> bool {
    present.fill(0);
    let Some(text) = text else { return false };
    let mut scan = Scan { text, at: 0 };
    if !scan.literal(b"frame_tick=") || scan.number().is_none() {
        return false;
    }
    let count = u64::try_from(present.len()).unwrap_or(u64::MAX);
    while scan.peek() != 0 {
        if scan.peek() != b' ' {
            return false;
        }
        scan.skip_space();
        let mut hex = [0u8; 2 * RECORD_BYTES + 1];
        let Some(capture) = scan.number() else { return false };
        if !scan.literal(b":") {
            return false;
        }
        let Some(apply) = scan.number() else { return false };
        if !scan.literal(b":") {
            return false;
        }
        let Some(length) = scan.hex(&mut hex) else { return false };
        if length != 2 * RECORD_BYTES {
            return false;
        }
        let Some(bytes) = c_api::unhex(&hex, length) else { return false };
        let Some(r) = c_api::decode(&bytes) else { return false };
        if u64::from(r.capture16) != capture & 0xffff || apply <= capture {
            return false;
        }
        if apply >= first && apply < first.wrapping_add(count) {
            let k = usize::try_from(apply - first).unwrap_or(usize::MAX);
            out[k] = r;
            present[k] = 1;
        }
    }
    true
}
