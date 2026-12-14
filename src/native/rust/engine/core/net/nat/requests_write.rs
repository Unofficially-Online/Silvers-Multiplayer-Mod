//! The datagrams the core sends: rendezvous requests to the relay (HELLO, FTEST, ASK, BYE: slot, instance, ++seq,
//! padded to REQUEST_MIN, rendezvous key) and peer messages (PROBE, ACK, CLOSE: slots, both instances, the nonce as
//! 16 hex, pair key, not padded), each sent only when it sealed.
use x4::Row;

use super::c_api::Sender;
use super::macs_compute::next_nonce;
use super::texts_encode::{msg_add, msg_add_u64, msg_bytes, msg_seal, msg_start, write_addr, written};
use super::types::{Addr, Core, FILTER_NAMES, MAPPING_NAMES, Msg, REQUEST_MIN};

/// A rendezvous request to server port `index` (C's nat_request): seq rises even when it does not seal.
pub fn send_request(n: &mut Core, index: usize, kind: &[u8], extra: Option<&[u8]>, send: &Sender) {
    let mut m = Msg::EMPTY;
    msg_start(&mut m, kind);
    msg_add_u64(&mut m, u64::from(n.cfg.slot));
    let instance = text_of(&n.instance_hex);
    msg_add(&mut m, &instance[..instance_length(&n.instance_hex)]);
    n.seq = n.seq.wrapping_add(1);
    msg_add_u64(&mut m, n.seq);
    if let Some(extra) = extra {
        msg_add(&mut m, extra);
    }
    if msg_seal(&mut m, &n.rkey, REQUEST_MIN) {
        send.to(n.cfg.server[index], &msg_bytes(&m)[..m.length]);
    }
}

/// HELLO with "lan|mapped|mapping|filter" (C's nat_send_hello; lan "-" unless shared).
pub fn send_hello(n: &mut Core, index: usize, send: &Sender) {
    let mut extra = [0u8; 96];
    let count = {
        let mut row = Row::begin(&mut extra);
        write_addr(&mut row, if n.cfg.share_lan != 0 { n.cfg.lan } else { Addr::NONE });
        row.append_text("|");
        write_addr(&mut row, n.cfg.mapped);
        row.append_text("|").append_chars(MAPPING_NAMES[n.mapping as usize].to_bytes());
        row.append_text("|").append_chars(FILTER_NAMES[n.filter as usize].to_bytes());
        row.length()
    };
    send_request(n, index, b"HELLO", Some(written(&extra, count)), send);
}

/// PROBE, ACK or CLOSE with `value` to `to`, sealed with slot k's pair key (C's nat_peer_message).
pub fn send_peer_message(n: &mut Core, k: usize, kind: &[u8], value: u64, to: Addr, send: &Sender) {
    let mut peer_instance = [0 as core::ffi::c_char; 17];
    super::texts_encode::encode_hex(&n.peer[k].instance, &mut peer_instance);
    let mut m = Msg::EMPTY;
    msg_start(&mut m, kind);
    msg_add_u64(&mut m, u64::from(n.cfg.slot));
    msg_add_u64(&mut m, k as u64);
    msg_add(&mut m, &text_of(&n.instance_hex)[..instance_length(&n.instance_hex)]);
    msg_add(&mut m, &text_of(&peer_instance)[..16]);
    let mut nonce = [0u8; 24];
    let count = {
        let mut row = Row::begin(&mut nonce);
        row.append_hex_u64_digits(value, 16);
        row.length()
    };
    msg_add(&mut m, written(&nonce, count));
    if msg_seal(&mut m, &n.peer[k].key, 0) {
        send.to(to, &msg_bytes(&m)[..m.length]);
    }
}

/// A PROBE to `to` with a new nonce kept in slot k's ring (C's nat_probe; the oldest is overwritten).
pub fn send_probe(n: &mut Core, k: usize, to: Addr, now: u64, send: &Sender) {
    let nonce = next_nonce(n);
    let p = &mut n.peer[k];
    let at = p.out_next as usize;
    p.out[at].nonce = nonce;
    p.out[at].sent = now;
    p.out_next = (p.out_next + 1) % super::types::NONCES;
    p.probes_sent = p.probes_sent.wrapping_add(1);
    send_peer_message(n, k, b"PROBE", nonce, to, send);
}

/// The bytes of a char row (the instance texts are hex: plain bytes).
fn text_of(row: &[core::ffi::c_char]) -> [u8; 17] {
    let mut text = [0u8; 17];
    for (to, &from) in text.iter_mut().zip(row) {
        *to = from as u8;
    }
    text
}

/// The length of a 0-terminated instance text (C's "%s": up to its 0).
fn instance_length(row: &[core::ffi::c_char]) -> usize {
    row.iter().position(|&c| c == 0).unwrap_or(row.len())
}
