//! Keys: a stream's key record, each epoch's subkey, the handshake's slot psk, HELLO MAC and session keys, and
//! the peer links' per-sender keys. Every derivation is keyed BLAKE2b over a 16-byte domain name and fields.
use x4::crypto;

use super::bytes_encode::{write_domain, write_le64};
use super::types::{
    CHANNEL_PEER, EPOCH_SHIFT, EVERYONE, HELLO_BYTES, KEY_BYTES, Key, Rx, SID_BYTES, Tx, WELCOME_BYTES,
};

/// A key record over `base` with its header fields, epoch shift EPOCH_SHIFT (C's wc_key_init: memset first).
pub fn compute_key(base: &[u8; KEY_BYTES], channel: u32, sender: u32, receiver: u32, generation: u32) -> Key {
    let mut k = Key::ZERO;
    k.base = *base;
    k.channel = channel as u8;
    k.sender = sender as u8;
    k.receiver = receiver as u8;
    k.generation = generation as u8;
    k.epoch_shift = EPOCH_SHIFT;
    k
}

/// A fresh sending stream (C's wc_tx_init: all zero, then the key; next counter 0).
pub fn compute_tx(
    t: &mut Tx,
    base: &[u8; KEY_BYTES],
    channel: u32,
    sender: u32,
    receiver: u32,
    generation: u32,
) {
    t.next = 0;
    t.k = compute_key(base, channel, sender, receiver, generation);
}

/// A fresh receiving stream (C's wc_rx_init: all zero, padding included, then the key).
pub fn compute_rx(
    r: &mut Rx,
    base: &[u8; KEY_BYTES],
    channel: u32,
    sender: u32,
    receiver: u32,
    generation: u32,
) {
    r.top = 0;
    r.any = 0;
    r.pad = [0; 4];
    r.bits = [0; super::types::WINDOW_WORDS];
    r.opened = 0;
    r.forged = 0;
    r.replayed = 0;
    r.k = compute_key(base, channel, sender, receiver, generation);
}

/// One epoch's subkey: BLAKE2b-256 keyed with the base over "X4MP subkey v1" | channel sender receiver
/// generation | epoch (LE) (C's wc_subkey).
pub fn compute_subkey(k: &Key, epoch: u64, out: &mut [u8; KEY_BYTES]) {
    let mut m = [0u8; 28];
    write_domain(&mut m, b"X4MP subkey v1");
    m[16] = k.channel;
    m[17] = k.sender;
    m[18] = k.receiver;
    m[19] = k.generation;
    write_le64(&mut m[20..], epoch);
    crypto::blake2b_keyed(out, &k.base, &m);
}

/// A slot's pre-shared key: BLAKE2b-256 keyed with the relay's master over "X4MP slot psk v1" | sid | slot
/// (C's wc_slot_psk).
pub fn compute_slot_psk(
    psk: &mut [u8; KEY_BYTES],
    master: &[u8; KEY_BYTES],
    sid: &[u8; SID_BYTES],
    slot: u32,
) {
    let mut m = [0u8; 33];
    write_domain(&mut m, b"X4MP slot psk v1");
    m[16..32].copy_from_slice(sid);
    m[32] = slot as u8;
    crypto::blake2b_keyed(psk, master, &m);
}

/// A HELLO's MAC: BLAKE2b-128 keyed with the psk over "X4MP hello v1" | sid | HELLO[0..72) (C's wc_hello_mac).
pub fn compute_hello_mac(mac: &mut [u8; 16], psk: &[u8; KEY_BYTES], sid: &[u8; SID_BYTES], hello: &[u8]) {
    let mut m = [0u8; 16 + SID_BYTES + 72];
    write_domain(&mut m, b"X4MP hello v1");
    m[16..32].copy_from_slice(sid);
    m[32..].copy_from_slice(&hello[..72]);
    crypto::blake2b_keyed(mac, psk, &m);
}

/// Both directions' base keys: BLAKE2b-512 keyed with the psk over "X4MP keys v1" | sid | HELLO | WELCOME |
/// shared secret; c2r the first half, r2c the second; the message and output wiped (C's wc_session_keys).
pub fn compute_session_keys(
    c2r: &mut [u8; KEY_BYTES],
    r2c: &mut [u8; KEY_BYTES],
    psk: &[u8; KEY_BYTES],
    sid: &[u8; SID_BYTES],
    hello: &[u8; HELLO_BYTES],
    welcome: &[u8; WELCOME_BYTES],
    shared: &[u8; 32],
) {
    let mut m = [0u8; 16 + SID_BYTES + HELLO_BYTES + WELCOME_BYTES + 32];
    let mut okm = [0u8; 64];
    write_domain(&mut m, b"X4MP keys v1");
    m[16..32].copy_from_slice(sid);
    m[32..32 + HELLO_BYTES].copy_from_slice(hello);
    m[32 + HELLO_BYTES..32 + HELLO_BYTES + WELCOME_BYTES].copy_from_slice(welcome);
    m[32 + HELLO_BYTES + WELCOME_BYTES..].copy_from_slice(shared);
    crypto::blake2b_keyed(&mut okm, psk, &m);
    c2r.copy_from_slice(&okm[..KEY_BYTES]);
    r2c.copy_from_slice(&okm[32..32 + KEY_BYTES]);
    crypto::wipe(&mut m);
    crypto::wipe(&mut okm);
}

/// Sender `sender`'s peer key: base = BLAKE2b-256 keyed with the group key over "X4MP peer v1" | sid | sender,
/// channel PEER, receiver EVERYONE; the base wiped (C's wc_peer_key).
pub fn compute_peer_key(group: &[u8; KEY_BYTES], sid: &[u8; SID_BYTES], generation: u32, sender: u32) -> Key {
    let mut m = [0u8; 33];
    let mut base = [0u8; KEY_BYTES];
    write_domain(&mut m, b"X4MP peer v1");
    m[16..32].copy_from_slice(sid);
    m[32] = sender as u8;
    crypto::blake2b_keyed(&mut base, group, &m);
    let k = compute_key(&base, CHANNEL_PEER, sender, EVERYONE, generation);
    crypto::wipe(&mut base);
    k
}
