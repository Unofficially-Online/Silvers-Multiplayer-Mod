//! The handshake's messages made: the player's HELLO ("X4H1" 1 slot clients lookahead | X25519 public | Ed25519
//! public | MAC) and the relay's WELCOME ("X4H1" 2 slot clients lookahead | X25519 public | relay signature).
use x4::crypto;

use super::bytes_decode::is_zero;
use super::bytes_encode::write_domain;
use super::keys_compute::{
    compute_hello_mac, compute_rx, compute_session_keys, compute_slot_psk, compute_tx,
};
use super::types::{
    CHANNEL_C2R, CHANNEL_R2C, Client, HELLO_BYTES, KEY_BYTES, LOOKAHEAD_MAX, RELAY, Rx, SID_BYTES, SLOTS_MAX,
    Tx, WELCOME_BYTES, WELCOME_MESSAGE_BYTES,
};

/// The message the relay signs: "X4MP welcome v1" | sid | HELLO | WELCOME[0..40) (C's wc_welcome_message).
pub fn encode_welcome_message(
    m: &mut [u8; WELCOME_MESSAGE_BYTES],
    sid: &[u8; SID_BYTES],
    hello: &[u8; HELLO_BYTES],
    welcome: &[u8],
) {
    write_domain(m, b"X4MP welcome v1");
    m[16..32].copy_from_slice(sid);
    m[32..32 + HELLO_BYTES].copy_from_slice(hello);
    m[32 + HELLO_BYTES..].copy_from_slice(&welcome[..40]);
}

/// The player's HELLO (C's wc_client_hello; None = NULL): fills `c`, consumes (wipes) both seeds, copies the HELLO
/// to `hello_out` when given; false refused with `c` untouched.
#[allow(clippy::too_many_arguments)]
pub fn encode_hello(
    c: Option<&mut Client>,
    sid: Option<&[u8; SID_BYTES]>,
    psk: Option<&[u8; KEY_BYTES]>,
    relay_pk: Option<&[u8; KEY_BYTES]>,
    slot: u32,
    clients: u32,
    lookahead: u32,
    x_seed: Option<&mut [u8; 32]>,
    sign_seed: Option<&mut [u8; 32]>,
    hello_out: Option<&mut [u8; HELLO_BYTES]>,
) -> bool {
    let (Some(c), Some(sid), Some(psk), Some(relay_pk), Some(x_seed), Some(sign_seed)) =
        (c, sid, psk, relay_pk, x_seed, sign_seed)
    else {
        return false;
    };
    if !(2..=SLOTS_MAX).contains(&clients) || !(1..=clients).contains(&slot) || lookahead > LOOKAHEAD_MAX {
        return false;
    }
    *c = Client {
        sid: [0; SID_BYTES],
        psk: [0; KEY_BYTES],
        relay_pk: [0; KEY_BYTES],
        x_secret: [0; 32],
        sign_sk: [0; 64],
        sign_pk: [0; KEY_BYTES],
        hello: [0; HELLO_BYTES],
        slot: 0,
        clients: 0,
        lookahead: 0,
        state: 0,
    };
    c.sid = *sid;
    c.psk = *psk;
    c.relay_pk = *relay_pk;
    c.x_secret = *x_seed;
    crypto::wipe(x_seed);
    crypto::ed25519_key_pair(&mut c.sign_sk, &mut c.sign_pk, sign_seed);
    c.slot = slot as u8;
    c.clients = clients as u8;
    c.lookahead = lookahead as u8;
    let h = &mut c.hello;
    h[..4].copy_from_slice(b"X4H1");
    h[4] = 1;
    h[5] = c.slot;
    h[6] = c.clients;
    h[7] = c.lookahead;
    let mut public = [0u8; 32];
    crypto::x25519_public_key(&mut public, &c.x_secret);
    h[8..40].copy_from_slice(&public);
    h[40..72].copy_from_slice(&c.sign_pk);
    let mut mac = [0u8; 16];
    compute_hello_mac(&mut mac, &c.psk, &c.sid, &h[..72]);
    h[72..88].copy_from_slice(&mac);
    if let Some(hello_out) = hello_out {
        *hello_out = c.hello;
    }
    c.state = 1;
    true
}

/// The relay's side (C's wc_relay_welcome; None = NULL): checks a HELLO and answers it into `welcome`, sets up
/// both streams; false refused. `x_seed` is wiped on every path but the NULL-argument one.
#[allow(clippy::too_many_arguments)]
pub fn encode_welcome(
    sid: Option<&[u8; SID_BYTES]>,
    master: Option<&[u8; KEY_BYTES]>,
    relay_secret: Option<&[u8; 64]>,
    clients: u32,
    lookahead: u32,
    hello: Option<&[u8]>,
    x_seed: Option<&mut [u8; 32]>,
    welcome: Option<&mut [u8; WELCOME_BYTES]>,
    slot: Option<&mut u32>,
    player_pk: Option<&mut [u8; KEY_BYTES]>,
    from_player: Option<&mut Rx>,
    to_player: Option<&mut Tx>,
) -> bool {
    let mut psk = [0u8; KEY_BYTES];
    let mut mac = [0u8; 16];
    let mut shared = [0u8; 32];
    let mut c2r = [0u8; KEY_BYTES];
    let mut r2c = [0u8; KEY_BYTES];
    let mut m = [0u8; WELCOME_MESSAGE_BYTES];
    let (
        Some(sid),
        Some(master),
        Some(relay_secret),
        Some(hello),
        Some(x_seed),
        Some(welcome),
        Some(slot),
        Some(player_pk),
        Some(from_player),
        Some(to_player),
    ) = (sid, master, relay_secret, hello, x_seed, welcome, slot, player_pk, from_player, to_player)
    else {
        return false;
    };
    if hello.len() != HELLO_BYTES
        || &hello[..4] != b"X4H1"
        || hello[4] != 1
        || u32::from(hello[6]) != clients
        || u32::from(hello[7]) != lookahead
        || !(2..=SLOTS_MAX).contains(&clients)
        || !(1..=clients).contains(&u32::from(hello[5]))
    {
        crypto::wipe(x_seed);
        return false;
    }
    let hello: &[u8; HELLO_BYTES] = hello.try_into().expect("hello");
    let mut ok = false;
    compute_slot_psk(&mut psk, master, sid, u32::from(hello[5]));
    compute_hello_mac(&mut mac, &psk, sid, hello);
    let hello_mac: &[u8; 16] = hello[72..88].try_into().expect("mac");
    if crypto::equal16(&mac, hello_mac) {
        welcome[..4].copy_from_slice(b"X4H1");
        welcome[4] = 2;
        welcome[5] = hello[5];
        welcome[6] = hello[6];
        welcome[7] = hello[7];
        let mut public = [0u8; 32];
        crypto::x25519_public_key(&mut public, x_seed);
        welcome[8..40].copy_from_slice(&public);
        encode_welcome_message(&mut m, sid, hello, &welcome[..]);
        let mut signature = [0u8; 64];
        crypto::ed25519_sign(&mut signature, relay_secret, &m);
        welcome[40..104].copy_from_slice(&signature);
        let their_public: &[u8; 32] = hello[8..40].try_into().expect("x25519 public");
        crypto::x25519(&mut shared, x_seed, their_public);
        if is_zero(&shared) {
            // A low-order public key.
            welcome.fill(0);
        } else {
            compute_session_keys(&mut c2r, &mut r2c, &psk, sid, hello, welcome, &shared);
            compute_rx(from_player, &c2r, CHANNEL_C2R, u32::from(hello[5]), RELAY, 0);
            compute_tx(to_player, &r2c, CHANNEL_R2C, RELAY, u32::from(hello[5]), 0);
            *slot = u32::from(hello[5]);
            player_pk.copy_from_slice(&hello[40..72]);
            ok = true;
        }
    }
    crypto::wipe(x_seed);
    crypto::wipe(&mut psk);
    crypto::wipe(&mut shared);
    crypto::wipe(&mut c2r);
    crypto::wipe(&mut r2c);
    ok
}
