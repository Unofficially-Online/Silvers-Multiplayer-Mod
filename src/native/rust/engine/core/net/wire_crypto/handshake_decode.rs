//! The handshake's answer read: the player checks the relay's WELCOME (pinned relay key) and derives both
//! directions.
use x4::crypto;

use super::bytes_decode::is_zero;
use super::handshake_encode::encode_welcome_message;
use super::keys_compute::{compute_rx, compute_session_keys, compute_tx};
use super::types::{
    CHANNEL_C2R, CHANNEL_R2C, Client, KEY_BYTES, RELAY, Rx, Tx, WELCOME_BYTES, WELCOME_MESSAGE_BYTES,
};

/// The player's side (C's wc_client_welcome; None = NULL): true established (state 2, x_secret and psk wiped);
/// false: not this handshake's WELCOME (ignored).
pub fn decode_welcome(
    c: Option<&mut Client>,
    welcome: Option<&[u8]>,
    to_relay: Option<&mut Tx>,
    from_relay: Option<&mut Rx>,
) -> bool {
    let mut m = [0u8; WELCOME_MESSAGE_BYTES];
    let mut shared = [0u8; 32];
    let mut c2r = [0u8; KEY_BYTES];
    let mut r2c = [0u8; KEY_BYTES];
    let Some(c) = c.filter(|c| c.state == 1) else {
        return false;
    };
    let (Some(welcome), Some(to_relay), Some(from_relay)) = (welcome, to_relay, from_relay) else {
        return false;
    };
    if welcome.len() != WELCOME_BYTES
        || &welcome[..4] != b"X4H1"
        || welcome[4] != 2
        || welcome[5] != c.slot
        || welcome[6] != c.clients
        || welcome[7] != c.lookahead
    {
        return false;
    }
    let welcome: &[u8; WELCOME_BYTES] = welcome.try_into().expect("welcome");
    encode_welcome_message(&mut m, &c.sid, &c.hello, welcome);
    let signature: &[u8; 64] = welcome[40..104].try_into().expect("signature");
    if !crypto::ed25519_check(signature, &c.relay_pk, &m) {
        return false;
    }
    let their_public: &[u8; 32] = welcome[8..40].try_into().expect("x25519 public");
    crypto::x25519(&mut shared, &c.x_secret, their_public);
    if is_zero(&shared) {
        return false;
    }
    compute_session_keys(&mut c2r, &mut r2c, &c.psk, &c.sid, &c.hello, welcome, &shared);
    compute_tx(to_relay, &c2r, CHANNEL_C2R, u32::from(c.slot), RELAY, 0);
    compute_rx(from_relay, &r2c, CHANNEL_R2C, RELAY, u32::from(c.slot), 0);
    crypto::wipe(&mut shared);
    crypto::wipe(&mut c2r);
    crypto::wipe(&mut r2c);
    crypto::wipe(&mut c.x_secret);
    crypto::wipe(&mut c.psk);
    c.state = 2;
    true
}
