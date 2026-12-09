//! NGGO, sealed: `NGGO|<3 or 4>|<token>|<slot>|<tick>`, for protocol 4 `|<k>` and an optional `/<hh>` drop mask,
//! then one `|<blob hex>` per player; NUL; one record signature per player, then the relay's permit signature.
//! Every other player's record signature and the relay's signature are checked; a dropped slot has an empty
//! record with a zero signature (the relay's signature covers it, the sealed channel covers the mask).
use x4::crypto::{self, crypto_blake2b_ctx};
use x4::{Row, os};

use crate::core::net::wire::CLIENTS_MAX;
use crate::core::net::wire_crypto::{
    BLOB_MAX, NO_SOURCE, SIG_BYTES, compute_permit_source, encode_records_begin, encode_records_end,
    encode_records_slot, hex_value, is_zero, unhex, verify_permit, verify_record,
};

use super::c_api::{blob_span, clients, elapsed_us, own_slot, session_token, window_k};
use super::decimal_decode::decode_decimal;
use super::state::STATE;
use super::types::{PERMIT_HEAD_BYTES, RING};

/// Where each player's blob hex lies in the permit's text.
struct Blobs {
    /// The first hex character of each player's blob.
    start: [usize; CLIENTS_MAX as usize],
    /// The hex characters of each player's blob.
    size: [usize; CLIENTS_MAX as usize],
}

/// Checks an authentic NGGO (C's wcg_permit; `text` the plaintext, `ascii` its ASCII length): parsed exactly,
/// every signature checked unless an identical copy of the tick was verified (cached). True when valid.
pub fn verify_permit_text(text: &[u8], ascii: usize, trailer: &[u8]) -> bool {
    let w = &STATE.wcg;
    let clients = clients();
    let mut head = [0u8; PERMIT_HEAD_BYTES];
    let n = encode_permit_head(&mut head);
    // A head longer than its buffer (C would compare past it) cannot occur: the token has 32 characters.
    if w.keyed.get() == 0
        || n <= 0
        || ascii <= n as usize
        || head.get(..n as usize) != Some(&text[..n as usize])
        || trailer.len() != (SIG_BYTES as u32).wrapping_mul(clients.wrapping_add(1)) as usize
    {
        return false;
    }
    let text_ascii = &text[..ascii];
    let mut tick = 0u64;
    let mut dropped = 0u32;
    let Some(blobs) = decode_fields(text_ascii, n as usize, &mut tick, &mut dropped) else {
        return false;
    };
    // A copy identical to a permit already verified is not verified again.
    let mut digest = [0u8; 32];
    crypto::blake2b(&mut digest, text);
    let ring = (tick % u64::from(RING)) as usize;
    if w.verified_used.at(ring) != 0 && w.verified_tick.at(ring) == tick && w.verified_hash.at(ring) == digest
    {
        w.cached.bump();
        return true;
    }
    let begin = os::performance_counter();
    let mut records = [0u8; 32];
    if !verify_records(text_ascii, &blobs, trailer, tick, dropped, &mut records) {
        return false;
    }
    let relay_sig: &[u8; SIG_BYTES] =
        trailer[SIG_BYTES * clients as usize..].try_into().expect("the relay's signature");
    if !verify_permit(
        Some(relay_sig),
        Some(&w.relay_pk.get()),
        Some(&w.sid.get()),
        tick,
        clients,
        window_k(),
        Some(&records),
    ) {
        return false;
    }
    let end = os::performance_counter();
    w.verify_us.set(w.verify_us.get().wrapping_add(elapsed_us(begin, end)));
    w.permits.bump();
    w.verified_used.set_at(ring, 1);
    w.verified_tick.set_at(ring, tick);
    w.verified_hash.set_at(ring, digest);
    true
}

/// Writes `NGGO|<4 with a window, else 3>|<token>|<slot>|` into `head` (C's snprintf into char[80]): its count.
fn encode_permit_head(head: &mut [u8; PERMIT_HEAD_BYTES]) -> i32 {
    let mut row = Row::begin(head);
    row.append_text("NGGO|").append_uint(if window_k() != 0 { 4 } else { 3 }).append_text("|");
    row.append_ctext(session_token()).append_text("|").append_uint(own_slot()).append_text("|");
    row.length()
}

/// Parses the fields after the head (tick, protocol 4's k and drop mask, each player's blob span), ending
/// exactly at the end of the ASCII part. None when malformed.
fn decode_fields(text: &[u8], mut at: usize, tick: &mut u64, dropped: &mut u32) -> Option<Blobs> {
    let ascii = text.len();
    let clients = clients();
    let window = window_k();
    let digits = decode_decimal(&text[at..], tick);
    if digits == 0 || *tick == 0 {
        return None;
    }
    at += digits;
    if window != 0 {
        let mut k = 0u64;
        if at >= ascii || text[at] != b'|' {
            return None;
        }
        let digits = decode_decimal(&text[at + 1..], &mut k);
        if digits == 0 || k != u64::from(window) {
            return None;
        }
        at += 1 + digits;
        if at + 2 < ascii && text[at] == b'/' {
            let (high, low) = (hex_value(text[at + 1]), hex_value(text[at + 2]));
            if high < 0 || low < 0 {
                return None;
            }
            *dropped = (high * 16 + low) as u32;
            if *dropped == 0 || dropped.wrapping_shr(clients) != 0 {
                return None;
            }
            at += 3;
        }
    }
    let mut blobs = Blobs { start: [0; CLIENTS_MAX as usize], size: [0; CLIENTS_MAX as usize] };
    // The gate allows at most CLIENTS_MAX players: the arrays cannot overflow.
    for i in 0..clients as usize {
        if at >= ascii || text[at] != b'|' {
            return None;
        }
        at += 1;
        blobs.start[i] = at;
        while at < ascii && text[at] != b'|' {
            at += 1;
        }
        blobs.size[i] = at - blobs.start[i];
        if !blob_span(&text[blobs.start[i]..at]) {
            return None;
        }
    }
    (at == ascii).then_some(blobs)
}

/// Checks each player's record signature and hashes every slot into `records` (dropped or sourceless: empty
/// with a zero signature; others verified and counted; own hashed only). False when any fails.
fn verify_records(
    text: &[u8],
    blobs: &Blobs,
    trailer: &[u8],
    tick: u64,
    dropped: u32,
    records: &mut [u8; 32],
) -> bool {
    let w = &STATE.wcg;
    let clients = clients();
    let window = window_k();
    let source = compute_permit_source(tick, window);
    let roster = w.roster.get();
    let sid = w.sid.get();
    let mut h = crypto_blake2b_ctx::zeroed();
    encode_records_begin(&mut h);
    for i in 0..clients as usize {
        let mut blob = [0u8; BLOB_MAX];
        let sig: &[u8; SIG_BYTES] =
            trailer[SIG_BYTES * i..SIG_BYTES * (i + 1)].try_into().expect("a signature");
        let bytes = blobs.size[i] / 2;
        if !unhex(&mut blob, &text[blobs.start[i]..blobs.start[i] + blobs.size[i]], bytes) {
            return false;
        }
        let slot = i as u32 + 1;
        if source == NO_SOURCE || (dropped >> i) & 1 != 0 {
            if bytes != 0 || !is_zero(sig) {
                return false;
            }
        } else if slot != own_slot() {
            if !verify_record(
                Some(sig),
                Some(&roster[i]),
                Some(&sid),
                slot,
                clients,
                window,
                source,
                Some(&blob[..bytes]),
                bytes,
            ) {
                return false;
            }
            w.records.bump();
        }
        encode_records_slot(&mut h, &blob[..bytes], sig);
    }
    encode_records_end(&mut h, records);
    true
}
