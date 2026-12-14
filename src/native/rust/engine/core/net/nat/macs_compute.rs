//! HMAC-SHA256 (digests_compute.rs, in C's order) and the probe nonces made from it: not random,
//! "nonce|" + own instance + the counter (little-endian) under the rendezvous key, read big-endian, never 0.
use super::digests_compute::{Sha256, sha256};
use super::types::Core;

/// HMAC-SHA256 of `data` under `key` (C's nat_hmac): a key over 64 bytes is hashed first, then zero-padded to 64.
pub fn hmac(key: &[u8], data: &[u8]) -> [u8; 32] {
    let mut k = [0u8; 64];
    if key.len() > 64 {
        k[..32].copy_from_slice(&sha256(key));
    } else {
        k[..key.len()].copy_from_slice(key);
    }
    let mut pad = [0u8; 64];
    for (p, &b) in pad.iter_mut().zip(&k) {
        *p = b ^ 0x36;
    }
    let mut c = Sha256::start();
    c.update(&pad);
    c.update(data);
    let inner = c.finish();
    for (p, &b) in pad.iter_mut().zip(&k) {
        *p = b ^ 0x5c;
    }
    let mut c = Sha256::start();
    c.update(&pad);
    c.update(&inner);
    c.finish()
}

/// The next probe nonce (C's nat_next_nonce): counts up, never 0.
pub fn next_nonce(n: &mut Core) -> u64 {
    let mut input = [0u8; 22];
    input[..6].copy_from_slice(b"nonce|");
    input[6..14].copy_from_slice(&n.cfg.instance);
    n.nonce_counter = n.nonce_counter.wrapping_add(1);
    input[14..22].copy_from_slice(&n.nonce_counter.to_le_bytes());
    let mac = hmac(&n.rkey, &input);
    let mut v = [0u8; 8];
    v.copy_from_slice(&mac[..8]);
    let v = u64::from_be_bytes(v);
    if v != 0 { v } else { 1 }
}
