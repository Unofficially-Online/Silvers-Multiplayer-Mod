//! Datagrams to the relay: unarmed as they are, armed sealed with the stream's next counter.
use crate::core::net::wire_crypto::encode_seal;

use super::c_api::relay_socket;
use super::state::STATE;
use super::types::STOP_INVALID;

/// Sends `n` bytes of `data` to the relay (C's gate_wire_send): unarmed unchanged; armed sealed, or -1 with
/// stop 106 (unless a stop is set) when not established or refused; else Winsock's answer.
pub fn send_datagram(data: &[u8], n: usize) -> i32 {
    let w = &STATE.wcg;
    if w.armed.get() == 0 {
        return x4::net::send_bytes(relay_socket(), data, n as i32);
    }
    let size = if w.established.get() != 0 { seal(data, n) } else { 0 };
    if size == 0 {
        if w.stop.get() == 0 {
            w.stop.set(STOP_INVALID);
        }
        return -1;
    }
    x4::net::send_bytes(relay_socket(), STATE.output.bytes_mut(), size as i32)
}

/// Seals `data` into the send buffer with the relay stream's next counter: the sealed size, 0 refused.
fn seal(data: &[u8], n: usize) -> usize {
    let w = &STATE.wcg;
    let mut tx = w.tx.get();
    let sid = w.sid.get();
    let size = encode_seal(Some(&mut tx), Some(&sid), Some(data), n, Some(STATE.output.bytes_mut()));
    w.tx.set(tx);
    size
}
