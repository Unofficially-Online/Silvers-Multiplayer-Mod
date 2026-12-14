//! The NGKEYS roster checked: the group key and every player's Ed25519 public key in slot order.
use x4::crypto;

use super::bytes_decode::is_zero;
use super::types::{KEY_BYTES, SLOTS_MAX};

/// True when the NGKEYS trailer (group key, then `clients` public keys in slot order) holds `own_pk` at `slot`,
/// a non-zero group key and pairwise distinct non-zero keys (C's wc_roster_check; None = NULL).
pub fn verify_roster(
    trailer: Option<&[u8]>,
    clients: u32,
    slot: u32,
    own_pk: Option<&[u8; KEY_BYTES]>,
) -> bool {
    let (Some(trailer), Some(own_pk)) = (trailer, own_pk) else {
        return false;
    };
    if !(2..=SLOTS_MAX).contains(&clients)
        || !(1..=clients).contains(&slot)
        || trailer.len() != KEY_BYTES * (1 + clients as usize)
        || is_zero(&trailer[..KEY_BYTES])
    {
        return false;
    }
    let keys = &trailer[KEY_BYTES..];
    let key =
        |i: usize| -> &[u8; KEY_BYTES] { keys[KEY_BYTES * i..KEY_BYTES * (i + 1)].try_into().expect("key") };
    if !crypto::equal32(key(slot as usize - 1), own_pk) {
        return false;
    }
    let clients = clients as usize;
    for i in 0..clients {
        if is_zero(key(i)) {
            return false;
        }
        for j in i + 1..clients {
            if key(i) == key(j) {
                return false;
            }
        }
    }
    true
}
