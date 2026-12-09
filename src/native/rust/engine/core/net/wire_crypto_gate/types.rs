//! The gate's wire crypto: its stop reasons, buffer sizes and the record of its state that C neighbours and tests
//! read field by field (C's wcg_state).
use x4::Cell;
use x4::crypto;

use crate::core::net::wire::{LOOKAHEAD_MAX, PERMIT_MAX, STATE_MAX};
use crate::core::net::wire_crypto::{
    Client, HELLO_BYTES, KEY_BYTES, Key, OVERHEAD_BYTES, Rx, SID_BYTES, SLOTS_MAX, Tx, WINDOW_WORDS,
};

/// Stop: an authentic datagram with invalid content, or a report that could not be sealed or signed
/// (WCG_STOP_INVALID).
pub const STOP_INVALID: u32 = 106;
/// Stop: no handshake within the session's time-out (WCG_STOP_HANDSHAKE).
pub const STOP_HANDSHAKE: u32 = 107;
/// Stop: the game window was closed (the gate's 6).
pub const STOP_WINDOW_CLOSED: u32 = 6;
/// Stop: a socket error other than a time-out (the gate's 8).
pub const STOP_SOCKET: u32 = 8;
/// Slots of the verified-permit cache, a permit of tick t in slot t % RING (WCG_RING).
pub const RING: u32 = LOOKAHEAD_MAX + 1;
/// The cache's slots as an array length.
pub const RING_SLOTS: usize = RING as usize;
/// The roster's slots as an array length (WC_SLOTS_MAX).
pub const ROSTER_SLOTS: usize = SLOTS_MAX as usize;
/// Bytes of the receive buffer: the longest permit, sealed (C's wcg_in).
pub const INPUT_BYTES: usize = PERMIT_MAX as usize + OVERHEAD_BYTES;
/// Bytes of the send buffer: the longest report, sealed (C's wcg_out).
pub const OUTPUT_BYTES: usize = STATE_MAX as usize + OVERHEAD_BYTES;
/// Bytes of the handshake's receive text (C's static text in wcg_establish).
pub const KEYS_TEXT_BYTES: usize = PERMIT_MAX as usize;
/// Milliseconds between two HELLOs or two key requests.
pub const RESEND_MS: u64 = 100;
/// Bytes of the NGKEYS head buffer (C's char head[96]).
pub const KEYS_HEAD_BYTES: usize = 96;
/// Bytes of the NGGO head buffer (C's char head[80]).
pub const PERMIT_HEAD_BYTES: usize = 80;
/// Bytes of the key request buffer (C's char request[96]).
pub const REQUEST_BYTES: usize = 96;

/// The gate's wire crypto state (C's wcg_state; the gate, peer links, lookahead, the hot join, leave and the
/// tests read fields). Written on the UI thread by arm_credential before the start, else on the main thread.
#[repr(C)]
pub struct Wcg {
    /// 1 once a credential armed the relay path (arm_credential; tests set it).
    pub armed: Cell<i32>,
    /// 1 once the relay's WELCOME was accepted (resolve_handshake).
    pub established: Cell<i32>,
    /// 1 once the roster (NGKEYS) is held (verify_keys; tests set it).
    pub keyed: Cell<i32>,
    /// The first stop reason, 0 while none (send, receive, accept; the gate and lookahead read and clear it).
    pub stop: Cell<u32>,
    /// The session id: the first 32 hex characters of the session token (resolve_handshake).
    pub sid: Cell<[u8; SID_BYTES]>,
    /// The relay's pinned Ed25519 public key (arm_credential).
    pub relay_pk: Cell<[u8; KEY_BYTES]>,
    /// The slot's pre-shared key until the HELLO is made, then wiped (arm_credential, resolve_handshake).
    pub psk: Cell<[u8; KEY_BYTES]>,
    /// BLAKE2b-256 of the credential text (arm_credential: a later arm must carry the same).
    pub credential: Cell<[u8; 32]>,
    /// The group key of NGKEYS (verify_keys; peer links read it).
    pub group: Cell<[u8; KEY_BYTES]>,
    /// Every player's Ed25519 public key, slot order (verify_keys; peer links read it).
    pub roster: Cell<[[u8; KEY_BYTES]; ROSTER_SLOTS]>,
    /// BLAKE2b-128 of the roster, for players to compare out of band (verify_keys).
    pub fingerprint: Cell<[u8; 16]>,
    /// This player's handshake state and signing keys (resolve_handshake; peer links sign with it).
    pub hs: Cell<Client>,
    /// The stream to the relay (sealed by send_datagram).
    pub tx: Cell<Tx>,
    /// The stream from the relay (opened by receive_datagram).
    pub rx: Cell<Rx>,
    /// The tick of each cached verified permit.
    pub verified_tick: Cell<[u64; RING_SLOTS]>,
    /// 1 where the cache slot holds a verified permit.
    pub verified_used: Cell<[i32; RING_SLOTS]>,
    /// BLAKE2b-256 of each cached permit's whole plaintext.
    pub verified_hash: Cell<[[u8; 32]; RING_SLOTS]>,
    /// HELLOs sent.
    pub hellos: Cell<u64>,
    /// Key requests sent.
    pub keyreqs: Cell<u64>,
    /// Reports signed.
    pub reports: Cell<u64>,
    /// Permits verified.
    pub permits: Cell<u64>,
    /// Permits found in the cache, not verified again.
    pub cached: Cell<u64>,
    /// Other players' record signatures verified.
    pub records: Cell<u64>,
    /// Datagrams dropped (not authentic, replays, or received before the handshake).
    pub dropped: Cell<u64>,
    /// Microseconds spent signing reports (status only).
    pub sign_us: Cell<u64>,
    /// Microseconds spent verifying permits (status only).
    pub verify_us: Cell<u64>,
    /// Milliseconds the handshake took.
    pub establish_ms: Cell<u64>,
}
x4::cell_struct!(Wcg {
    armed,
    established,
    keyed,
    stop,
    sid,
    relay_pk,
    psk,
    credential,
    group,
    roster,
    fingerprint,
    hs,
    tx,
    rx,
    verified_tick,
    verified_used,
    verified_hash,
    hellos,
    keyreqs,
    reports,
    permits,
    cached,
    records,
    dropped,
    sign_us,
    verify_us,
    establish_ms,
});

/// An all-zero handshake state (C's zeroed static).
const CLIENT_ZERO: Client = Client {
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

impl Wcg {
    /// All zero (C's static at load).
    pub const fn new() -> Self {
        Self {
            armed: Cell::new(0),
            established: Cell::new(0),
            keyed: Cell::new(0),
            stop: Cell::new(0),
            sid: Cell::new([0; SID_BYTES]),
            relay_pk: Cell::new([0; KEY_BYTES]),
            psk: Cell::new([0; KEY_BYTES]),
            credential: Cell::new([0; 32]),
            group: Cell::new([0; KEY_BYTES]),
            roster: Cell::new([[0; KEY_BYTES]; ROSTER_SLOTS]),
            fingerprint: Cell::new([0; 16]),
            hs: Cell::new(CLIENT_ZERO),
            tx: Cell::new(Tx { k: Key::ZERO, next: 0 }),
            rx: Cell::new(Rx {
                k: Key::ZERO,
                top: 0,
                any: 0,
                pad: [0; 4],
                bits: [0; WINDOW_WORDS],
                opened: 0,
                forged: 0,
                replayed: 0,
            }),
            verified_tick: Cell::new([0; RING_SLOTS]),
            verified_used: Cell::new([0; RING_SLOTS]),
            verified_hash: Cell::new([[0; 32]; RING_SLOTS]),
            hellos: Cell::new(0),
            keyreqs: Cell::new(0),
            reports: Cell::new(0),
            permits: Cell::new(0),
            cached: Cell::new(0),
            records: Cell::new(0),
            dropped: Cell::new(0),
            sign_us: Cell::new(0),
            verify_us: Cell::new(0),
            establish_ms: Cell::new(0),
        }
    }
}

/// Wipes the secrets of a stack copy of the handshake state once it is written back (C works on the record in
/// place and leaves no copy).
pub fn wipe_copy(hs: &mut Client) {
    crypto::wipe(&mut hs.psk);
    crypto::wipe(&mut hs.x_secret);
    crypto::wipe(&mut hs.sign_sk);
}
