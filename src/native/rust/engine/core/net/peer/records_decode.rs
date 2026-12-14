//! Datagrams on the peer socket: the relay's answers, the NAT module's own (NGNAT|), a wire crypto record of a
//! routed peer, or `NGPREC|1|<token>|<slot>|<tick>|<clients>|<k>|<blob>|<signature>` through the crypto module.
use x4::Row;
use x4::net::SocketAddress;

use crate::core::net::wire_crypto::{BLOB_MAX, PeerOuts, SIG_BYTES, decode_peer_datagram};

use super::answers_decode::decode_answer;
use super::c_api::{
    blob_span, clients, crypto_open, crypto_roster, crypto_sid, crypto_verify, decode_decimal, nat_datagram,
    session_token, window_k,
};
use super::records_encode::keys_ready;
use super::records_latch::{drop_datagram, latch_record};
use super::state::STATE;
use super::types::{DATAGRAM_BYTES, HEAD_BYTES, LINKS_ACTIVE, SIGNATURE_HEX_MAX, VERSION};

/// The routed peer whose route is exactly `from` (address and port as stored), or 0 (C's peer_source_slot).
fn source_slot(from: &SocketAddress) -> u32 {
    let routes = STATE.routes.get();
    for i in 0..clients() {
        let route = &routes[i as usize];
        if STATE.routed.get() & (1u32 << i) != 0 && route.address == from.address && route.port == from.port {
            return i + 1;
        }
    }
    0
}

/// Takes one datagram from `from` (C's peer_datagram): from the relay's address a relay answer (only without a
/// 0 inside; never a stop), else a peer record. 0 or the stop reason.
pub fn decode_datagram(data: &[u8], from: &SocketAddress) -> u32 {
    let relay = STATE.relay.get();
    if from.address == relay.address && from.port == relay.port {
        let n = data.len();
        if n >= DATAGRAM_BYTES {
            return drop_datagram();
        }
        let plain = STATE.plain.bytes_mut();
        plain[..n].copy_from_slice(data);
        plain[n] = 0;
        if !data.contains(&0) {
            decode_answer(&plain[..n]);
        }
        return 0;
    }
    decode_record(data, from)
}

/// A peer's datagram (C's peer_record): the NAT module's, an unrouted sender's (the NAT module may consume it),
/// a wire crypto record, or a stub-path text record. 0 or the stop reason.
fn decode_record(data: &[u8], from: &SocketAddress) -> u32 {
    if data.starts_with(b"NGNAT|") {
        return if nat_datagram(from, data) { 0 } else { drop_datagram() };
    }
    let slot = if STATE.links.get() == LINKS_ACTIVE { source_slot(from) } else { 0 };
    if slot == 0 {
        return if nat_datagram(from, data) { 0 } else { drop_datagram() };
    }
    if super::c_api::crypto_armed() {
        return decode_sealed_record(slot, data); // with wire crypto nothing in the clear is taken
    }
    decode_text_record(slot, data)
}

/// A wire crypto record (C's peer_wc_record): authentic under the group key and of the routed sender only;
/// counted forged when authentic but wrong. 0 or the stop reason.
fn decode_sealed_record(slot: u32, data: &[u8]) -> u32 {
    let mut sender = 0u32;
    let mut tick = 0u64;
    let mut bytes = [0u8; BLOB_MAX];
    let mut sig = [0u8; SIG_BYTES];
    let mut length = 0usize;
    let opened = if keys_ready() {
        let keys = STATE.wc_keys.get();
        let roster = crypto_roster();
        // decode_peer_datagram asks by the sender's slot, 1..clients; both arrays hold slot 1 at index 0.
        decode_peer_datagram(
            Some(|s: usize| &keys[s - 1]),
            Some(|s: usize| &roster[s - 1]),
            Some(&crypto_sid()),
            clients(),
            window_k(),
            Some(data),
            PeerOuts {
                slot: Some(&mut sender),
                tick: Some(&mut tick),
                blob: Some(&mut bytes),
                blob_n: Some(&mut length),
                sig: Some(&mut sig),
            },
        )
    } else {
        0
    };
    if opened == -2 {
        STATE.forged.bump(); // a group key holder forged it: never applied (evidence: the status)
    }
    if opened != 1 || sender != slot {
        return drop_datagram();
    }
    const DIGITS: &[u8; 16] = b"0123456789abcdef";
    let mut hex = [0u8; 2 * BLOB_MAX + 1];
    for (i, &b) in bytes[..length].iter().enumerate() {
        hex[2 * i] = DIGITS[usize::from(b >> 4)];
        hex[2 * i + 1] = DIGITS[usize::from(b & 15)];
    }
    hex[2 * length] = 0;
    latch_record(slot, tick, &hex[..2 * length])
}

/// A stub-path text record (C's peer_record after the routing): opened by the crypto module into the plain
/// buffer, then this session's head with the routed sender's slot, the fields and the signature, all exact.
fn decode_text_record(slot: u32, data: &[u8]) -> u32 {
    let plain_n = crypto_open(data);
    if plain_n == 0 || plain_n >= DATAGRAM_BYTES {
        return drop_datagram();
    }
    STATE.plain.bytes_mut()[plain_n] = 0;
    let plain: &[u8] = STATE.plain.bytes_mut();
    let text = &plain[..plain_n];
    if text.contains(&0) {
        return drop_datagram();
    }
    let mut head = [0u8; HEAD_BYTES];
    let h = {
        let mut row = Row::begin(&mut head);
        row.append_text("NGPREC|").append_uint(VERSION).append_text("|").append_ctext(session_token());
        row.append_text("|").append_uint(slot).append_text("|");
        row.length()
    };
    // A head past its buffer (C would compare past it) cannot occur: the token has 32 characters.
    if h <= 0 || plain_n <= h as usize || head.get(..h as usize).is_none_or(|head| !text.starts_with(head)) {
        return drop_datagram();
    }
    let Some((tick, blob, at)) = decode_fields(text, h as usize) else {
        return drop_datagram();
    };
    let signature_n = plain_n - at - 1;
    if !blob_span(&text[blob..at])
        || signature_n > SIGNATURE_HEX_MAX as usize
        || !blob_span(&text[at + 1..])
        || !crypto_verify(slot, at, signature_n)
    {
        return drop_datagram();
    }
    latch_record(slot, tick, &text[blob..at])
}

/// The tick, clients and k fields after the head at `at` (clients and k must be ours), then the blob up to the
/// last field's '|': the tick, the blob's start and the position of that '|'.
fn decode_fields(text: &[u8], mut at: usize) -> Option<(u64, usize, usize)> {
    let plain = text.len();
    let mut tick = 0u64;
    let mut value = 0u64;
    let expected = [u64::from(clients()), u64::from(window_k())];
    let digits = decode_decimal(&text[at..], &mut tick);
    if digits == 0 || at + digits >= plain || text[at + digits] != b'|' {
        return None;
    }
    at += digits + 1;
    for wanted in expected {
        let digits = decode_decimal(&text[at..], &mut value);
        if digits == 0 || value != wanted || at + digits >= plain || text[at + digits] != b'|' {
            return None;
        }
        at += digits + 1;
    }
    let blob = at;
    while at < plain && text[at] != b'|' {
        at += 1;
    }
    (at < plain).then_some((tick, blob, at))
}
