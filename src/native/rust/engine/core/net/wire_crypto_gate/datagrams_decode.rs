//! Datagrams from the relay: unarmed as received; armed opened, then NGKEYS consumed, NGGO checked, other
//! protocol text passed on. A forged or replayed datagram is dropped; an authentic invalid one stops (106).
use crate::core::net::wire_crypto::{Opened, PLAIN_MAX, decode_datagram};

use super::c_api::relay_socket;
use super::keys_verify::verify_keys;
use super::permits_verify::verify_permit_text;
use super::state::STATE;
use super::types::{INPUT_BYTES, STOP_INVALID};

/// Receives one relay datagram into `reply` (C's gate_wire_recv; `reply` holds capacity + 1 bytes): unarmed
/// recv's answer; armed the opened ASCII part's length, 0 dropped or consumed, negative a socket error.
pub fn receive_datagram(reply: &mut [u8], capacity: i32) -> i32 {
    let w = &STATE.wcg;
    if w.armed.get() == 0 {
        return x4::net::recv_bytes(relay_socket(), reply, capacity);
    }
    let input = STATE.input.bytes_mut();
    let n = x4::net::recv_bytes(relay_socket(), input, INPUT_BYTES as i32);
    if n < 0 {
        return n;
    }
    let mut size = 0usize;
    if capacity <= 0
        || w.established.get() == 0
        || !open(&input[..n as usize], &mut reply[..(capacity as usize).min(PLAIN_MAX)], &mut size)
    {
        w.dropped.bump();
        if capacity > 0 {
            reply[0] = 0;
        }
        return 0;
    }
    accept(reply, size)
}

/// Opens `input` with the stream from the relay into `plain`: true when authentic and fresh (C's wc_open == 1).
fn open(input: &[u8], plain: &mut [u8], size: &mut usize) -> bool {
    let w = &STATE.wcg;
    let mut rx = w.rx.get();
    let sid = w.sid.get();
    let opened = decode_datagram(Some(&mut rx), Some(&sid), Some(input), Some(plain), Some(size));
    w.rx.set(rx);
    opened.code() == Opened::Opened.code()
}

/// Takes the opened plaintext `text[0..size)` (C's wcg_accept): its ASCII part's length, 0-terminated; 0 when
/// consumed (NGKEYS) or refused (stop 106 unless a stop is set).
pub fn accept(text: &mut [u8], size: usize) -> i32 {
    let nul = text[..size].iter().position(|&b| b == 0);
    let mut ascii = nul.unwrap_or(size);
    let ok = {
        let body = &text[..size];
        let trailer = nul.map(|at| &body[at + 1..]);
        if ascii >= 7 && body.starts_with(b"NGKEYS|") {
            let ok = verify_keys(&body[..ascii], trailer);
            ascii = 0;
            ok
        } else if ascii >= 5 && body.starts_with(b"NGGO|") {
            trailer.is_some_and(|trailer| verify_permit_text(body, ascii, trailer))
        } else {
            nul.is_none()
        }
    };
    if !ok {
        let w = &STATE.wcg;
        if w.stop.get() == 0 {
            w.stop.set(STOP_INVALID);
        }
        ascii = 0;
    }
    text[ascii] = 0;
    ascii as i32
}
