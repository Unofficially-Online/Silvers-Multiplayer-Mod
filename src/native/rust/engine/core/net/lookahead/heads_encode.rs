//! The heads of the relay's datagrams to this client: `<kind>|4|<token>|<slot>|`.
use x4::Row;

use super::c_api::{own_slot, session_token};
use super::types::HEAD_BYTES;

/// Writes `<kind>|4|<token>|<slot>|` into `head` (C's snprintf into char[64]): snprintf's count (it may pass the
/// buffer, then the head is refused by the caller), -1 when the text could not be made.
pub fn encode_head(kind: &str, head: &mut [u8; HEAD_BYTES]) -> i32 {
    let mut row = Row::begin(head);
    row.append_text(kind).append_text("|4|").append_ctext(session_token()).append_text("|");
    row.append_uint(own_slot()).append_text("|");
    row.length()
}

/// The head's `n` bytes when it is usable (0 < n < HEAD_BYTES), as C's `n <= 0 || n >= sizeof(head)` refusal.
pub fn usable(head: &[u8; HEAD_BYTES], n: i32) -> Option<&[u8]> {
    let n = usize::try_from(n).ok().filter(|&n| n > 0 && n < HEAD_BYTES)?;
    Some(&head[..n])
}
