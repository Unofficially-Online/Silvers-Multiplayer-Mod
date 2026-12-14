//! Reading the wire's texts: lowercase hex (uppercase refused), canonical decimals, "a.b.c.d:port" or "-", the
//! 16-hex nonce, and the split of an NGNAT datagram into its '|' fields. Texts are given without their 0.
use super::types::{Addr, DATAGRAM_MAX, FIELDS_MAX};

/// Decodes exactly 2 * out.len() lowercase hex characters into `out` (C's nat_unhex); false on any other text.
/// `out` may be partly written then, as C.
pub fn decode_hex(text: &[u8], out: &mut [u8]) -> bool {
    if text.len() != 2 * out.len() {
        return false;
    }
    for (i, &c) in text.iter().enumerate() {
        let v = match c {
            b'0'..=b'9' => c - b'0',
            b'a'..=b'f' => c - b'a' + 10,
            _ => return false,
        };
        if i & 1 != 0 {
            out[i / 2] |= v;
        } else {
            out[i / 2] = v << 4;
        }
    }
    true
}

/// A canonical decimal of 1..15 digits, no leading zero (but "0"), at most `max` (C's nat_uint).
pub fn decode_uint(text: &[u8], max: u64) -> Option<u64> {
    let n = text.len();
    if n == 0 || n > 15 || (n > 1 && text[0] == b'0') {
        return None;
    }
    let mut v: u64 = 0;
    for &c in text {
        if !c.is_ascii_digit() {
            return None;
        }
        v = v * 10 + u64::from(c - b'0');
    }
    (v <= max).then_some(v)
}

/// "a.b.c.d:port" with canonical numbers (ip not 0, port 1..65535), or "-" for none (C's nat_addr_parse).
pub fn decode_addr(text: &[u8]) -> Option<Addr> {
    if text == b"-" {
        return Some(Addr::NONE);
    }
    let at = |i: usize| text.get(i).copied().unwrap_or(0); // C reads up to the text's 0
    let mut ip: u32 = 0;
    let mut v: u64 = 0;
    let mut p = 0;
    for i in 0..5 {
        let mut end = p;
        while at(end).is_ascii_digit() {
            end += 1;
        }
        let n = end - p;
        if n == 0 || n >= 8 {
            return None;
        }
        if i < 4 {
            v = decode_uint(&text[p..end], 255)?;
            if at(end) != if i < 3 { b'.' } else { b':' } {
                return None;
            }
            ip = ip << 8 | v as u32;
        } else {
            v = decode_uint(&text[p..end], 65535)?;
            if v == 0 || at(end) != 0 {
                return None;
            }
        }
        p = end + 1;
    }
    if ip == 0 {
        return None;
    }
    Some(Addr { ip, port: v as u16 })
}

/// A nonce: 16 lowercase hex, big-endian (C's nat_nonce_parse).
pub fn decode_nonce(text: &[u8]) -> Option<u64> {
    let mut b = [0u8; 8];
    if !decode_hex(text, &mut b) {
        return None;
    }
    Some(u64::from_be_bytes(b))
}

/// An NGNAT datagram split on '|' (C's nat_fields): the copy with each '|' made 0, and where each field starts.
pub struct Fields {
    /// The datagram's copy, 0-terminated, its separators 0.
    pub buffer: [u8; DATAGRAM_MAX + 1],
    /// Where field i starts in `buffer`.
    pub starts: [usize; FIELDS_MAX as usize],
    /// Fields found.
    pub n: u32,
}

impl Fields {
    /// Nothing split yet.
    pub const EMPTY: Fields =
        Fields { buffer: [0; DATAGRAM_MAX + 1], starts: [0; FIELDS_MAX as usize], n: 0 };

    /// Field i's text (up to its 0).
    pub fn field(&self, i: usize) -> &[u8] {
        let start = self.starts[i];
        let end = self.buffer[start..].iter().position(|&c| c == 0).map_or(self.buffer.len(), |e| start + e);
        &self.buffer[start..end]
    }
}

/// Splits `data` into `out` (C's nat_split): true for 6..512 bytes starting "NGNAT|", no 0 inside, 4..20 fields and
/// version "1". `out` is written as C writes it, also when the answer is false after the copy.
pub fn split(data: &[u8], out: &mut Fields) -> bool {
    let length = data.len();
    if !(6..=DATAGRAM_MAX).contains(&length) || &data[..6] != b"NGNAT|" {
        return false;
    }
    out.buffer[..length].copy_from_slice(data);
    out.buffer[length] = 0;
    if out.buffer[..length].contains(&0) {
        return false;
    }
    out.n = 0;
    let mut p = 0;
    loop {
        if out.n == FIELDS_MAX {
            return false;
        }
        out.starts[out.n as usize] = p;
        out.n += 1;
        let Some(bar) = out.buffer[p..length].iter().position(|&c| c == b'|') else {
            break;
        };
        out.buffer[p + bar] = 0;
        p += bar + 1;
    }
    out.n >= 4 && out.field(1) == b"1"
}
