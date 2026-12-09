//! The relay's two notices to this client: NGSTOP (stop at a reported tick) and NGDROP (this client was dropped).
use super::decimal_decode::decode_decimal;
use super::heads_encode::{encode_head, usable};
use super::types::HEAD_BYTES;

/// `NGSTOP|4|<token>|<slot>|<tick>` for a tick this client reported (C's lookahead_stop; None = NULL): the relay
/// answers the report it holds, which may lag the newest by up to k.
pub fn is_stop(reply: Option<&[u8]>, completed: u64) -> bool {
    decode_notice("NGSTOP", reply).is_some_and(|tick| tick <= completed)
}

/// `NGDROP|4|<token>|<slot>|<tick>`: the relay dropped this client (C's lookahead_dropped_notice; None = NULL).
pub fn is_drop_notice(reply: Option<&[u8]>) -> bool {
    decode_notice("NGDROP", reply).is_some()
}

/// The tick of a notice `<kind>|4|<token>|<slot>|<tick>` that is exactly that text, else None.
fn decode_notice(kind: &str, reply: Option<&[u8]>) -> Option<u64> {
    let mut head = [0u8; HEAD_BYTES];
    let n = encode_head(kind, &mut head);
    let reply = reply?;
    let head = usable(&head, n)?;
    if reply.len() <= head.len() || reply[..head.len()] != *head {
        return None;
    }
    let mut tick = 0;
    let digits = decode_decimal(&reply[head.len()..], &mut tick);
    (digits != 0 && head.len() + digits == reply.len()).then_some(tick)
}
