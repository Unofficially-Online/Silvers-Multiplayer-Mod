//! Writing the wire's texts: lowercase hex, "a.b.c.d:port" or "-", and the messages `NGNAT|1|TYPE|...|mac` built
//! field by field with C's snprintf limits, sealed with the first 16 bytes of HMAC-SHA256 as 32 hex (padded to
//! REQUEST_MIN bytes for rendezvous requests).
use core::ffi::c_char;

use x4::Row;

use super::macs_compute::hmac;
use super::types::{Addr, DATAGRAM_MAX, Msg};

/// Writes `bytes` as lowercase hex and a 0 into `out` (C's nat_hex; out needs 2 * len + 1).
pub fn encode_hex(bytes: &[u8], out: &mut [c_char]) {
    const DIGITS: &[u8; 16] = b"0123456789abcdef";
    for (i, &b) in bytes.iter().enumerate() {
        out[2 * i] = DIGITS[usize::from(b >> 4)] as c_char;
        out[2 * i + 1] = DIGITS[usize::from(b & 15)] as c_char;
    }
    out[2 * bytes.len()] = 0;
}

/// Writes "-" for none, else "a.b.c.d:port" into `out` (C's nat_addr_format): snprintf's count.
pub fn format_addr(a: Addr, out: &mut [u8]) -> i32 {
    let mut row = Row::begin(out);
    write_addr(&mut row, a);
    row.length()
}

/// Appends "-" for none, else "a.b.c.d:port" to `row`.
pub fn write_addr(row: &mut Row<'_>, a: Addr) {
    if a.ip == 0 {
        row.append_text("-");
        return;
    }
    row.append_uint(a.ip >> 24).append_text(".").append_uint((a.ip >> 16) & 255).append_text(".");
    row.append_uint((a.ip >> 8) & 255).append_text(".").append_uint(a.ip & 255).append_text(":");
    row.append_uint(u32::from(a.port));
}

/// The text of `out` up to snprintf's count, as far as it was written.
pub fn written(out: &[u8], n: i32) -> &[u8] {
    let n = usize::try_from(n).unwrap_or(0).min(out.len().saturating_sub(1));
    &out[..n]
}

/// Starts `NGNAT|1|<type>` (C's nat_msg_start: snprintf into the 513-byte buffer).
pub fn msg_start(m: &mut Msg, kind: &[u8]) {
    m.bad = 0;
    let mut text = [0u8; DATAGRAM_MAX + 1];
    let n = {
        let mut row = Row::begin(&mut text);
        row.append_text("NGNAT|1|").append_chars(kind);
        row.length()
    };
    let length = usize::try_from(n).unwrap_or(0);
    let kept = length.min(DATAGRAM_MAX); // snprintf's text and its 0; the rest of the buffer is left
    copy_into(&mut m.data[..=kept], &text[..=kept]);
    m.length = length;
}

/// Appends '|' and `text` (C's nat_msg_addf with the text already formatted): bad when the '|' or the text do not
/// fit before DATAGRAM_MAX; vsnprintf's cut text and 0 stay in the buffer then, the length does not move.
pub fn msg_add(m: &mut Msg, text: &[u8]) {
    if m.length + 1 >= DATAGRAM_MAX {
        m.bad = 1;
        return;
    }
    m.data[m.length] = b'|' as c_char;
    m.length += 1;
    let room = DATAGRAM_MAX - m.length;
    let kept = text.len().min(room - 1);
    for (to, &from) in m.data[m.length..].iter_mut().zip(&text[..kept]) {
        *to = from as c_char;
    }
    m.data[m.length + kept] = 0;
    if text.len() >= room {
        m.bad = 1;
    } else {
        m.length += text.len();
    }
}

/// Appends '|' and a decimal (C's "%u" / "%llu").
pub fn msg_add_u64(m: &mut Msg, value: u64) {
    let mut text = [0u8; 24];
    let n = {
        let mut row = Row::begin(&mut text);
        row.append_u64(value);
        row.length()
    };
    msg_add(m, written(&text, n));
}

/// Seals the message (C's nat_msg_seal): with `pad_to`, a '|' and dots so the whole datagram is pad_to bytes; then
/// '|' and the MAC of everything before it as 32 hex. False (bad) when it does not fit.
pub fn msg_seal(m: &mut Msg, key: &[u8], pad_to: usize) -> bool {
    if pad_to != 0 {
        let tail = 1 + 1 + 32; // "|" pad "|" mac
        if m.length + tail > pad_to {
            m.bad = 1;
            return false;
        }
        let pad = pad_to - m.length - tail;
        m.data[m.length] = b'|' as c_char;
        m.length += 1;
        for byte in &mut m.data[m.length..m.length + pad] {
            *byte = b'.' as c_char;
        }
        m.length += pad;
    }
    if m.bad != 0 || m.length + 33 > DATAGRAM_MAX {
        m.bad = 1;
        return false;
    }
    let mut text = [0u8; DATAGRAM_MAX];
    for (to, &from) in text.iter_mut().zip(&m.data[..m.length]) {
        *to = from as u8;
    }
    let mac = hmac(key, &text[..m.length]);
    m.data[m.length] = b'|' as c_char;
    m.length += 1;
    encode_hex(&mac[..16], &mut m.data[m.length..]);
    m.length += 32;
    true
}

/// The message's text as bytes (what the send callback gets).
pub fn msg_bytes(m: &Msg) -> [u8; DATAGRAM_MAX + 1] {
    let mut text = [0u8; DATAGRAM_MAX + 1];
    for (to, &from) in text.iter_mut().zip(m.data.iter()) {
        *to = from as u8;
    }
    text
}

/// Copies `from` into the char buffer `to`, byte for byte.
fn copy_into(to: &mut [c_char], from: &[u8]) {
    for (to, &from) in to.iter_mut().zip(from) {
        *to = from as c_char;
    }
}
