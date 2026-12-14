//! NGKEYS: `NGKEYS|1|<token>|<slot>|1` NUL group key | the N players' Ed25519 public keys in slot order.
use x4::{Row, crypto};

use crate::core::net::wire_crypto::{KEY_BYTES, verify_roster};

use super::c_api::{clients, own_slot, session_token};
use super::state::STATE;
use super::types::KEYS_HEAD_BYTES;

/// Checks an NGKEYS (C's wcg_keys): this client's head and key at its slot; the first one is kept (group key,
/// roster, fingerprint), a later one must carry the same keys. True when valid.
pub fn verify_keys(text: &[u8], trailer: Option<&[u8]>) -> bool {
    let mut head = [0u8; KEYS_HEAD_BYTES];
    let n = encode_keys_head(&mut head);
    let w = &STATE.wcg;
    let clients = clients();
    // A head longer than its buffer (C would compare past it) cannot occur: the token has 32 characters.
    if n <= 0
        || text.len() != n as usize
        || head.get(..text.len()) != Some(text)
        || !verify_roster(trailer, clients, own_slot(), Some(&w.hs.get().sign_pk))
    {
        return false;
    }
    let trailer = trailer.expect("trailer");
    let keys = &trailer[KEY_BYTES..KEY_BYTES + KEY_BYTES * clients as usize];
    if w.keyed.get() != 0 {
        return w.group.get()[..] == trailer[..KEY_BYTES] && roster_bytes_equal(keys);
    }
    let mut group = [0u8; KEY_BYTES];
    group.copy_from_slice(&trailer[..KEY_BYTES]);
    w.group.set(group);
    let mut roster = w.roster.get();
    for (slot, key) in roster.iter_mut().zip(keys.chunks_exact(KEY_BYTES)) {
        slot.copy_from_slice(key);
    }
    w.roster.set(roster);
    w.keyed.set(1);
    // Players compare this roster fingerprint and their own key out of band with each other and the relay.
    let mut fingerprint = [0u8; 16];
    crypto::blake2b(&mut fingerprint, keys);
    w.fingerprint.set(fingerprint);
    true
}

/// Writes `NGKEYS|1|<token>|<slot>|1` into `head` (C's snprintf into char[96]): snprintf's count.
fn encode_keys_head(head: &mut [u8; KEYS_HEAD_BYTES]) -> i32 {
    let mut row = Row::begin(head);
    row.append_text("NGKEYS|1|").append_ctext(session_token()).append_text("|");
    row.append_uint(own_slot()).append_text("|1");
    row.length()
}

/// True when the stored roster's first keys equal `keys` byte for byte (C's memcmp over 32 * clients bytes).
fn roster_bytes_equal(keys: &[u8]) -> bool {
    let roster = STATE.wcg.roster.get();
    roster.iter().flatten().take(keys.len()).eq(keys.iter())
}
