//! NGPFAIL|1|<token>|<slot>|<completed tick>|<reason>: the relay hears of a peer stop before the gate stops.
use x4::{Row, net};

use super::c_api::{
    completed_tick, crypto_armed, crypto_established, own_slot, relay_socket, session_token, wire_send,
};
use super::types::{TEXT_BYTES, VERSION};

/// Sends the fail notice over the relay connection (C's peer_notify): plain while the wire crypto is unarmed,
/// sealed once it is established, not at all in between, nor when the text does not fit or there is no relay.
pub fn write_notice(reason: u32) {
    let mut text = [0u8; TEXT_BYTES];
    let n = {
        let mut row = Row::begin(&mut text);
        row.append_text("NGPFAIL|").append_uint(VERSION).append_text("|").append_ctext(session_token());
        row.append_text("|").append_uint(own_slot()).append_text("|").append_u64(completed_tick());
        row.append_text("|").append_uint(reason);
        row.length()
    };
    if n <= 0 || n as usize >= TEXT_BYTES || relay_socket() == net::INVALID_SOCKET {
        return;
    }
    if !crypto_armed() {
        net::send_bytes(relay_socket(), &text, n);
    } else if crypto_established() {
        wire_send(&text[..n as usize]); // sealed like every datagram on the relay path
    }
}
