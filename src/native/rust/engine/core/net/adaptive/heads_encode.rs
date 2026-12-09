//! The heads of protocol 5's datagrams: `<kind>|5|<token>|<slot>|`, and the short hellos built the same way.
use x4::Row;

use super::c_api::{own_slot, session_token};
use super::types::HEAD_BYTES;

/// Writes `<kind>|5|<token>|<slot>|` into `head` (C's snprintf into char[64]): snprintf's count (it may pass the
/// buffer, then the head is refused by the caller), -1 when the text could not be made.
pub fn encode_head(kind: &str, head: &mut [u8; HEAD_BYTES]) -> i32 {
    let mut row = Row::begin(head);
    row.append_text(kind).append_text("|5|").append_ctext(session_token()).append_text("|");
    row.append_uint(own_slot()).append_text("|");
    row.length()
}

/// The head's `n` bytes when it is usable (0 < n < HEAD_BYTES), as C's `n <= 0 || n >= sizeof(head)` refusal.
pub fn usable(head: &[u8; HEAD_BYTES], n: i32) -> Option<&[u8]> {
    let n = usize::try_from(n).ok().filter(|&n| n > 0 && n < HEAD_BYTES)?;
    Some(&head[..n])
}

/// Writes `<kind>|5|<token>|<slot>|<value>` into `out` (C's snprintf): its length when it fits (0 < n < size),
/// else None, as C sends only then.
pub fn encode_line(kind: &str, value: u32, out: &mut [u8]) -> Option<usize> {
    let size = out.len();
    let mut row = Row::begin(out);
    row.append_text(kind).append_text("|5|").append_ctext(session_token()).append_text("|");
    row.append_uint(own_slot()).append_text("|").append_uint(value);
    usize::try_from(row.length()).ok().filter(|&n| n > 0 && n < size)
}
