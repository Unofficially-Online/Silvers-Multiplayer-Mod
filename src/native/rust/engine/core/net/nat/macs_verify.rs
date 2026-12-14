//! The MAC check of a received NGNAT datagram: '|' and 32 lowercase hex at the end, equal to the first 16 bytes of
//! HMAC-SHA256 of everything before them.
use super::macs_compute::hmac;

/// Whether `data` ends in '|' and the 32-hex MAC of everything before it under `key` (C's nat_verify; the 16
/// bytes compared without an early exit).
pub fn verify(data: &[u8], key: &[u8]) -> bool {
    let length = data.len();
    if length < 34 || data[length - 33] != b'|' {
        return false;
    }
    let mut got = [0u8; 16];
    if !super::texts_decode::decode_hex(&data[length - 32..], &mut got) {
        return false;
    }
    let mac = hmac(key, &data[..length - 33]);
    let mut diff = 0u8;
    for (a, b) in mac.iter().zip(&got) {
        diff |= a ^ b;
    }
    diff == 0
}
