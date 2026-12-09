//! Peer links: the version, the ring, the stop reasons, the link states and one apply tick's held records.
use crate::core::net::wire::{BLOB_ROW_BYTES, CLIENTS_MAX};

/// The `|1|` field of every NGP* text (PEER_VERSION).
pub const VERSION: u32 = 1;
/// Apply ticks held, slot tick % RING (PEER_RING); a live record is never more than 2k+m+3 <= 19 past F.
pub const RING: u32 = 32;
/// The ring as an array length.
pub const RING_SLOTS: usize = RING as usize;
/// Stop: a peer copy differs from the relay's permit (PEER_STOP_MISMATCH).
pub const STOP_MISMATCH: u32 = 104;
/// Stop: two different peer copies of one record (PEER_STOP_EQUIVOCATION).
pub const STOP_EQUIVOCATION: u32 = 108;
/// Bytes of a peer datagram buffer; a datagram this long or longer is dropped (PEER_DATAGRAM_MAX).
pub const DATAGRAM_MAX: u32 = 2048;
/// The datagram buffers as an array length.
pub const DATAGRAM_BYTES: usize = DATAGRAM_MAX as usize;
/// Hex characters of a stub-path signature at most (PEER_SIGNATURE_HEX_MAX).
pub const SIGNATURE_HEX_MAX: u32 = 256;
/// Milliseconds between two NGPHELLOs (PEER_HELLO_MS).
pub const HELLO_MS: u32 = 100;
/// Datagrams one drain reads at most.
pub const DRAIN_ROUNDS: u32 = 64;
/// Players a record set holds at most (GATE_CLIENTS_MAX).
pub const CLIENTS: usize = CLIENTS_MAX as usize;
/// Bytes of the text buffers of the hello, the fail notice and the heads.
pub const TEXT_BYTES: usize = 128;
/// Bytes of the answer and record head buffers (C's char head[96]).
pub const HEAD_BYTES: usize = 96;

/// Link state: off (PEER_OFF).
pub const LINKS_OFF: u32 = 0;
/// Link state: saying NGPHELLO until the relay answers (PEER_HELLO).
pub const LINKS_HELLO: u32 = 1;
/// Link state: the addresses came; records go to the routed peers (PEER_ACTIVE).
pub const LINKS_ACTIVE: u32 = 2;
/// Link state: the relay refused; relay only (PEER_REFUSED).
pub const LINKS_REFUSED: u32 = 3;
/// Link state: the peer socket could not be opened; relay only (PEER_FAILED).
pub const LINKS_FAILED: u32 = 4;

/// One apply tick's records (C's peer_entry): never on the wire.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Entry {
    /// The apply tick T (a record of tick c applies at c + 1 + k).
    pub tick: u64,
    /// 1 while the slot holds this tick.
    pub used: u32,
    /// Bit slot-1 per record held.
    pub have: u32,
    /// 1 once the relay's permit filled it (C's final).
    pub is_final: u32,
    /// 1 once the tick ran on these records.
    pub ran: u32,
    /// peer_now_us when all N records were held (0: not yet).
    pub complete_us: i64,
    /// peer_now_us when the permit came.
    pub permit_us: i64,
    /// Each player's blob hex, 0-terminated.
    pub blobs: [[u8; BLOB_ROW_BYTES]; CLIENTS],
}

impl Entry {
    /// An empty slot (C's memset to 0).
    pub const EMPTY: Entry = Entry {
        tick: 0,
        used: 0,
        have: 0,
        is_final: 0,
        ran: 0,
        complete_us: 0,
        permit_us: 0,
        blobs: [[0; BLOB_ROW_BYTES]; CLIENTS],
    };
}
