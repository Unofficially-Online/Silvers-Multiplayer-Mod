//! The relay's forwarded copies: `NGFWD|5|<token>|<own slot>|<from>|<source>|<blob>`, another client's proposal of
//! tick <source>, kept by proposal tick until a tick runs on it. Malformed or out-of-window copies are ignored.
use super::c_api::{blob_span, clients, decode_decimal, own_slot};
use super::copies_resolve::{copy_bytes, text_of};
use super::entries_set::refuse;
use super::heads_encode::{encode_head, usable};
use super::state::STATE;
use super::types::{FWD_RING, HEAD_BYTES, STOP_FORWARD_TWICE};

/// Reads one NGFWD datagram (C's adapt_fwd_receive): 0 kept or ignored, else the stop reason.
pub fn receive_copy(reply: &[u8]) -> u32 {
    let length = reply.len();
    let mut head = [0u8; HEAD_BYTES];
    let h = encode_head("NGFWD", &mut head);
    let Some(head) = usable(&head, h) else {
        return 0;
    };
    if length <= head.len() || reply[..head.len()] != *head {
        return 0;
    }
    let mut at = head.len();
    let mut from = 0;
    let n = decode_decimal(&reply[at..], &mut from);
    if n == 0 {
        return 0;
    }
    at += n;
    let mut source = 0;
    if at >= length || reply[at] != b'|' {
        return 0;
    }
    at += 1;
    let n = decode_decimal(&reply[at..], &mut source);
    if n == 0 {
        return 0;
    }
    at += n;
    if at >= length || reply[at] != b'|' {
        return 0;
    }
    at += 1;
    let blob = &reply[at..];
    if STATE.forward.get() == 0
        || from == 0
        || from > u64::from(clients())
        || from == u64::from(own_slot())
        || !blob_span(blob)
    {
        return 0;
    }
    let cursor = STATE.cursor.get();
    if source < cursor || source >= cursor.wrapping_add(u64::from(FWD_RING)) {
        STATE.copies_stale.bump();
        return 0;
    }
    keep_copy(source, (from - 1) as usize, blob)
}

/// Keeps slot from+1's copy of `source` (index `from` = slot-1), or checks it against the one held: 0, or
/// STOP_FORWARD_TWICE when two copies differ.
fn keep_copy(source: u64, from: usize, blob: &[u8]) -> u32 {
    let slot = (source % u64::from(FWD_RING)) as usize;
    let bit = 1u32 << from;
    let twice = STATE.copies.with_mut(|all| {
        let f = &mut all[slot];
        if f.used == 0 || f.source != source {
            f.used = 1;
            f.source = source;
            f.have = 0;
        }
        if f.have & bit != 0 {
            let held = text_of(&f.blobs[from]);
            return Some(held.len() != blob.len() || held.iter().zip(blob).any(|(&a, &b)| a as u8 != b));
        }
        copy_bytes(&mut f.blobs[from], blob);
        f.have |= bit;
        None
    });
    match twice {
        Some(true) => {
            refuse(c"forward_twice");
            STOP_FORWARD_TWICE
        }
        Some(false) => {
            STATE.copy_duplicates.bump();
            0
        }
        None => {
            STATE.copies_received.bump();
            0
        }
    }
}
