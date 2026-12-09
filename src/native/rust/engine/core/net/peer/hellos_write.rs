//! NGPHELLO|1|<token>|<slot>|<clients>|<k>|<m> from the peer socket to the relay, every 100 ms until it answers.
use x4::Row;
use x4::net::INVALID_SOCKET;

use super::c_api::{clients, own_slot, session_token, window_k};
use super::socket_arm::{send_to_peer, socket};
use super::state::STATE;
use super::types::{HELLO_MS, LINKS_HELLO, TEXT_BYTES, VERSION};

/// Says NGPHELLO when due (C's peer_hello): only while saying hello with a socket; the time is stamped even when
/// the text could not be made.
pub fn write_hello(now: u64) {
    if STATE.links.get() != LINKS_HELLO
        || socket() == INVALID_SOCKET
        || (STATE.hello_sent.get() != 0 && now.wrapping_sub(STATE.hello_ms.get()) < u64::from(HELLO_MS))
    {
        return;
    }
    let mut text = [0u8; TEXT_BYTES];
    let n = {
        let mut row = Row::begin(&mut text);
        row.append_text("NGPHELLO|").append_uint(VERSION).append_text("|").append_ctext(session_token());
        row.append_text("|").append_uint(own_slot()).append_text("|").append_uint(clients());
        row.append_text("|").append_uint(window_k()).append_text("|").append_int(STATE.window.get());
        row.length()
    };
    if n > 0 && (n as usize) < TEXT_BYTES {
        send_to_peer(&STATE.relay.get(), &text, n as usize);
    }
    STATE.hello_ms.set(now);
    STATE.hello_sent.set(1);
}
