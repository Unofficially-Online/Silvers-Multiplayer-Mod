//! The wire crypto's sizes and channels, and the records C callers hold (C: core/net/wire_crypto/types.h; the
//! layouts are checked against C's at every test program's start).

/// Key bytes: base keys, subkeys, public keys, psks (C's WC_KEY).
pub const KEY_BYTES: usize = 32;
/// Session id bytes: the session token's 16 bytes (C's WC_SID).
pub const SID_BYTES: usize = 16;
/// Ed25519 signature bytes (C's WC_SIG).
pub const SIG_BYTES: usize = 64;
/// Sealed datagram header bytes (C's WC_HEADER).
pub const HEADER_BYTES: usize = 16;
/// Poly1305 tag bytes (C's WC_TAG).
pub const TAG_BYTES: usize = 16;
/// Bytes a sealed datagram adds: header and tag (C's WC_OVERHEAD).
pub const OVERHEAD_BYTES: usize = HEADER_BYTES + TAG_BYTES;
/// Longest plaintext a datagram seals (C's WC_PLAIN_MAX).
pub const PLAIN_MAX: usize = 8192;
/// Most players in a session (C's WC_SLOTS_MAX).
pub const SLOTS_MAX: u32 = 8;
/// Widest lookahead in ticks (C's WC_LOOKAHEAD_MAX).
pub const LOOKAHEAD_MAX: u32 = 8;
/// Longest blob in bytes: the wire's 480 hex characters (C's WC_BLOB_MAX).
pub const BLOB_MAX: usize = 240;
/// Replay window, in counters below the highest seen (C's WC_WINDOW).
pub const WINDOW: u64 = 1024;
/// Subkey epoch = counter >> 16 (C's WC_EPOCH_SHIFT).
pub const EPOCH_SHIFT: u32 = 16;
/// HELLO bytes (C's WC_HELLO).
pub const HELLO_BYTES: usize = 88;
/// WELCOME bytes (C's WC_WELCOME).
pub const WELCOME_BYTES: usize = 104;
/// An input record's bytes before its blob (C's WC_RECORD_HEAD).
pub const RECORD_HEAD: usize = 46;
/// Longest input record (C's WC_RECORD_MAX).
pub const RECORD_MAX: usize = RECORD_HEAD + BLOB_MAX;
/// A permit message's bytes (C's WC_PERMIT_MESSAGE).
pub const PERMIT_MESSAGE_BYTES: usize = 84;
/// A peer record's bytes before its blob: slot clients lookahead 0 tick(8) length(2) (C's WC_PEER_HEAD).
pub const PEER_HEAD: usize = 14;
/// Longest sealed peer datagram (C's WC_PEER_MAX).
pub const PEER_MAX: usize = OVERHEAD_BYTES + PEER_HEAD + BLOB_MAX + SIG_BYTES;
/// A permit's source tick when it has none (C's WC_NO_SOURCE).
pub const NO_SOURCE: u64 = u64::MAX;
/// The relay's slot number on a channel (C's WC_RELAY).
pub const RELAY: u32 = 0;
/// The receiver of a peer datagram: every peer (C's WC_EVERYONE).
pub const EVERYONE: u32 = 0xff;
/// A credential text's length: "x4c1:" 64 hex ":" 64 hex (C's WC_CREDENTIAL_LENGTH).
pub const CREDENTIAL_LENGTH: usize = 134;
/// Channel: player to relay (C's WC_C2R).
pub const CHANNEL_C2R: u32 = 1;
/// Channel: relay to player (C's WC_R2C).
pub const CHANNEL_R2C: u32 = 2;
/// Channel: peer links (C's WC_PEER).
pub const CHANNEL_PEER: u32 = 3;
/// Words of the replay window's bitmap.
pub const WINDOW_WORDS: usize = (WINDOW / 64) as usize;
/// A WELCOME's signed prefix (16-byte name, session id, HELLO, WELCOME[0..40)).
pub const WELCOME_MESSAGE_BYTES: usize = 16 + SID_BYTES + HELLO_BYTES + 40;

/// One direction's base key and the header fields it seals under (C's wc_key).
#[repr(C)]
#[derive(Clone, Copy, Debug)]
pub struct Key {
    /// The base key every epoch's subkey derives from.
    pub base: [u8; KEY_BYTES],
    /// The channel (CHANNEL_*).
    pub channel: u8,
    /// The sending slot (RELAY for the relay).
    pub sender: u8,
    /// The receiving slot (EVERYONE on peer links).
    pub receiver: u8,
    /// The key generation.
    pub generation: u8,
    /// Counter bits per epoch (EPOCH_SHIFT; the relay library may set others).
    pub epoch_shift: u32,
}

/// A sending stream: its key and the next counter (C's wc_tx).
#[repr(C)]
#[derive(Clone, Copy, Debug)]
pub struct Tx {
    /// The stream's key.
    pub k: Key,
    /// The next counter to seal with; u64::MAX refuses.
    pub next: u64,
}

/// A receiving stream: its key, the replay window and counts (C's wc_rx).
#[repr(C)]
#[derive(Clone, Copy, Debug)]
pub struct Rx {
    /// The stream's key.
    pub k: Key,
    /// The highest counter opened.
    pub top: u64,
    /// 1 once a counter was opened (C's int).
    pub any: i32,
    /// C's padding before `bits`, zeroed where C's memset zeroes it.
    pub pad: [u8; 4],
    /// The window's bitmap: counter c at word (c / 64) % 16, bit c % 64.
    pub bits: [u64; WINDOW_WORDS],
    /// Datagrams opened.
    pub opened: u64,
    /// Datagrams refused as not authentic.
    pub forged: u64,
    /// Datagrams refused as replays or too old.
    pub replayed: u64,
}

/// A player's handshake state (C's wc_client).
#[repr(C)]
#[derive(Clone, Copy, Debug)]
pub struct Client {
    /// The session id.
    pub sid: [u8; SID_BYTES],
    /// The slot's pre-shared key (wiped once established).
    pub psk: [u8; KEY_BYTES],
    /// The relay's pinned Ed25519 public key.
    pub relay_pk: [u8; KEY_BYTES],
    /// The ephemeral X25519 secret (wiped once established).
    pub x_secret: [u8; 32],
    /// The player's Ed25519 secret key.
    pub sign_sk: [u8; 64],
    /// The player's Ed25519 public key.
    pub sign_pk: [u8; KEY_BYTES],
    /// The HELLO sent.
    pub hello: [u8; HELLO_BYTES],
    /// The player's slot.
    pub slot: u8,
    /// The session's players.
    pub clients: u8,
    /// The session's lookahead.
    pub lookahead: u8,
    /// 1: HELLO made; 2: established.
    pub state: u8,
}

impl Key {
    /// All zero (C's memset).
    pub const ZERO: Key =
        Key { base: [0; KEY_BYTES], channel: 0, sender: 0, receiver: 0, generation: 0, epoch_shift: 0 };
}
