//! The relay's NGSYNC datagram read: `NGSYNC|1|<token>|<slot>|<compared>|<mismatches>|<first>|<diverged>|
//! <digests>|<rtt>|<k>|<pilot>[|<more>]`. Only the head is parsed; the rest is kept as sent.
use x4::Row;

use super::c_api::{own_slot, session_token};
use super::state::STATE;
use super::types::{HEAD_BYTES, TEXT_MAX_BYTES};

/// Takes the datagram when it is this client's NGSYNC (C's sync_view_receive; None = NULL): true when it was ours,
/// taken or refused (a refusal counts and changes nothing else); false for anything else.
pub fn decode_datagram(reply: Option<&[u8]>) -> bool {
    let mut head = [0u8; HEAD_BYTES];
    let n = {
        let mut row = Row::begin(&mut head);
        row.append_text("NGSYNC|1|").append_ctext(session_token()).append_text("|").append_uint(own_slot());
        row.append_text("|");
        row.length()
    };
    let Some(reply) = reply else {
        return false;
    };
    if n <= 0
        || n as usize >= HEAD_BYTES
        || reply.len() <= n as usize
        || reply[..n as usize] != head[..n as usize]
    {
        return false;
    }
    let rest = &reply[n as usize..];
    if rest.len() >= TEXT_MAX_BYTES {
        STATE.refused.bump();
        return true;
    }
    if !rest.iter().all(|&c| is_verdict_char(c)) {
        STATE.refused.bump();
        return true;
    }
    STATE.text.with_mut(|text| {
        for (to, &from) in text.iter_mut().zip(rest) {
            *to = from as core::ffi::c_char;
        }
        text[rest.len()] = 0;
    });
    STATE.count.bump();
    STATE.at_ms.set(x4::net::tick_count_ms());
    true
}

/// A character the verdict's fields may hold: `|`, `,`, `:`, `-`, decimal digits, lowercase hex.
fn is_verdict_char(c: u8) -> bool {
    matches!(c, b'|' | b',' | b':' | b'-' | b'0'..=b'9' | b'a'..=b'f')
}
