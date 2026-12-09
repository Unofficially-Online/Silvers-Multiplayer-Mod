//! The permit parser: `NGGO|4|<token>|<slot>|<T>|<k>[/<mask>][~E.N.H]|<blob 1>|...|<blob N>`. The tick and k are
//! made canonical by printing them again and comparing the text; the checks run in C's order, which decides which
//! stop a bad permit gives.
use core::ffi::{c_char, c_int};

use x4::Row;

use crate::core::net::wire::PERMIT_MAX;

use super::c_api::{
    clients, join_unsealed_ok, own_slot, peer_on, peer_permit, permit_blobs, rate_field, rate_note, window_k,
};
use super::decimal_decode::decode_decimal;
use super::heads_encode::{encode_head, usable};
use super::reports_write::{report_sent_ms, slot_of};
use super::state::STATE;
use super::types::{
    OwnProposal, PERMIT_AHEAD, PERMIT_CONFLICT, PERMIT_DROPPED, PERMIT_IGNORED, PERMIT_RATE_REFUSED,
    PREFIX_BYTES, RateEntry,
};

/// Reads one permit (C's lookahead_permit_receive; None = NULL) against the completed tick: 1 (or peer
/// links' answer) when held or an identical copy, PERMIT_IGNORED, or a refusal (types.rs's PERMIT_* codes).
pub fn receive_permit(reply: Option<&[u8]>, completed: u64) -> c_int {
    let k = u64::from(window_k());
    let mut head = [0u8; super::types::HEAD_BYTES];
    let n = encode_head("NGGO", &mut head);
    let Some(reply) = reply else {
        return PERMIT_IGNORED;
    };
    let length = reply.len();
    let Some(head) = usable(&head, n) else {
        return PERMIT_IGNORED;
    };
    let mut tick = 0;
    if length >= PERMIT_MAX as usize
        || length <= head.len()
        || reply[..head.len()] != *head
        || decode_decimal(&reply[head.len()..], &mut tick) == 0
    {
        return PERMIT_IGNORED;
    }

    // The canonical prefix: the head, the tick and k printed again.
    let mut prefix = [0u8; PREFIX_BYTES];
    let p = {
        let mut row = Row::begin(&mut prefix);
        row.append_chars(head).append_u64(tick).append_text("|").append_uint(window_k());
        row.length()
    };
    let Some(mut p) = usize::try_from(p).ok().filter(|&p| p > 0 && p < PREFIX_BYTES) else {
        return PERMIT_IGNORED;
    };
    if length < p || reply[..p] != prefix[..p] {
        return PERMIT_IGNORED;
    }

    // k/<mask>: the relay dropped these slots (DropBarrier).
    let mut mask: u32 = 0;
    if length > p + 3 && reply[p] == b'/' {
        let (Some(high), Some(low)) = (hex_digit(reply[p + 1]), hex_digit(reply[p + 2])) else {
            return PERMIT_IGNORED;
        };
        if p + 3 >= PREFIX_BYTES {
            return PERMIT_IGNORED;
        }
        mask = high * 16 + low;
        if mask == 0 || mask.wrapping_shr(clients()) != 0 || peer_on() {
            return PERMIT_AHEAD;
        }
        if mask.wrapping_shr(own_slot().wrapping_sub(1)) & 1 != 0 {
            return PERMIT_DROPPED;
        }
        prefix[p..p + 3].copy_from_slice(&reply[p..p + 3]);
        p += 3;
        prefix[p] = 0;
    }

    // ~E.N.H: the newest rate entry when the relay issued this permit (core/tick_rate.h), if any.
    let mut rate = RateEntry::default();
    let rate_n = rate_field(&reply[p..], &mut rate);
    let Ok(rate_n) = usize::try_from(rate_n) else {
        return PERMIT_IGNORED;
    };
    if rate_n > 0 && p + rate_n >= PREFIX_BYTES {
        return PERMIT_IGNORED;
    }
    if rate_n > 0 {
        if peer_on() {
            return PERMIT_AHEAD; // peer links run past the permits: no rate changes there
        }
        prefix[p..p + rate_n].copy_from_slice(&reply[p..p + rate_n]);
        p += rate_n;
        prefix[p] = 0;
    }

    let stale = tick <= completed;
    if stale && !peer_on() {
        STATE.stale.bump();
        return PERMIT_IGNORED;
    }
    if !stale && tick - completed > 1 + k {
        return PERMIT_AHEAD;
    }
    let mut own = OwnProposal::Empty;
    if tick > k {
        let source = tick - 1 - k;
        let slot = slot_of(source);
        if join_unsealed_ok(source) {
            own = OwnProposal::Any;
        } else {
            if report_sent_ms(slot, source).is_none() {
                if stale {
                    STATE.stale.bump();
                    return PERMIT_IGNORED;
                }
                return PERMIT_AHEAD;
            }
            own = OwnProposal::Sealed(slot);
        }
    }
    let ok = permit_blobs(reply, &prefix, own_slot(), clients(), own);
    if ok <= 0 {
        return ok;
    }
    check_blobs(tick, completed, k, mask, stale, &rate)
}

/// The checks after wire's blob parse (the second half of C's lookahead_permit_receive), then the permit is held.
fn check_blobs(tick: u64, completed: u64, k: u64, mask: u32, stale: bool, rate: &RateEntry) -> c_int {
    let clients = clients() as usize;
    if tick <= k && (0..clients).any(|i| STATE.scratch.at2(i, 0) != 0) {
        return PERMIT_AHEAD;
    }
    if mask != 0 && tick <= k {
        return PERMIT_AHEAD;
    }
    if (0..clients).any(|i| mask.wrapping_shr(i as u32) & 1 != 0 && STATE.scratch.at2(i, 0) != 0) {
        return PERMIT_AHEAD; // a stand-in carries nothing
    }
    let dropped = STATE.dropped_mask.get();
    if !stale && (mask & dropped) != dropped {
        return PERMIT_CONFLICT; // a drop is never undone
    }
    if stale {
        // peer links: a tick already run is checked
        STATE.stale.bump();
        let ok = peer_permit(tick);
        return if ok < 0 { ok } else { PERMIT_IGNORED };
    }
    if rate_note(rate, completed) != 0 {
        return PERMIT_RATE_REFUSED; // stop 232 (trate_why)
    }
    let slot = slot_of(tick);
    let held = STATE.permits.with_mut(|permits| {
        let permit = &permits[slot];
        (permit.used != 0 && permit.tick == tick).then_some(permit.mask)
    });
    if let Some(held_mask) = held {
        if held_mask != mask {
            return PERMIT_CONFLICT;
        }
        if !held_blobs_equal(slot, clients) {
            return PERMIT_CONFLICT;
        }
        STATE.duplicates.bump();
        return peer_permit(tick);
    }
    hold(slot, tick, mask, clients);
    if tick - completed > STATE.ahead_max_ticks.get() {
        STATE.ahead_max_ticks.set(tick - completed);
    }
    peer_permit(tick)
}

/// Whether the held permit's first `clients` blobs equal the parsed ones (C's strcmp of each).
fn held_blobs_equal(slot: usize, clients: usize) -> bool {
    STATE.permits.with_mut(|permits| {
        STATE.scratch.with_mut(|scratch| {
            (0..clients).all(|i| text_of(&permits[slot].blobs[i]) == text_of(&scratch[i]))
        })
    })
}

/// Keeps the parsed permit in `slot`: tick, used, mask, then each client's blob with its 0 (C's strlen + 1 copy).
fn hold(slot: usize, tick: u64, mask: u32, clients: usize) {
    STATE.permits.with_mut(|permits| {
        STATE.scratch.with_mut(|scratch| {
            let permit = &mut permits[slot];
            permit.tick = tick;
            permit.used = 1;
            permit.mask = mask;
            for (blob, parsed) in permit.blobs.iter_mut().zip(scratch.iter()).take(clients) {
                let length = text_of(parsed).len();
                blob[..=length].copy_from_slice(&parsed[..=length]);
            }
        })
    });
}

/// The text of a 0-terminated row, without its 0.
pub fn text_of(row: &[c_char]) -> &[c_char] {
    let end = row.iter().position(|&c| c == 0).unwrap_or(row.len());
    &row[..end]
}

/// A lowercase hex digit's value (C's mask parse: digits and a..f only).
fn hex_digit(c: u8) -> Option<u32> {
    match c {
        b'0'..=b'9' => Some(u32::from(c - b'0')),
        b'a'..=b'f' => Some(u32::from(c - b'a') + 10),
        _ => None,
    }
}
