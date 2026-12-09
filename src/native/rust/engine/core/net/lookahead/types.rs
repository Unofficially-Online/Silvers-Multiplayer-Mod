//! The window's sizes, the stop reasons it answers, the permit parser's answers and the two ring records.
use core::ffi::{c_char, c_int};

use crate::core::net::wire::{BLOB_ROW_BYTES, CLIENTS_MAX, FORWARD_MAX, STATE_MAX};

/// Ring slots of reports and permits: the window k, with forwarding k+m (LOOKAHEAD_RING).
pub const RING: usize = FORWARD_MAX as usize + 1;
/// Clients a permit carries at most (GATE_CLIENTS_MAX).
pub const CLIENTS: usize = CLIENTS_MAX as usize;
/// Bytes of a report's datagram buffer, its 0 included (GATE_STATE_MAX).
pub const PACKET_BYTES: usize = STATE_MAX as usize;
/// A report not sent for this long is sent again while waiting (LOOKAHEAD_RESEND_MS).
pub const RESEND_MS: u64 = 100;
/// Older reports a new report takes along as copies (LOOKAHEAD_REDUNDANT; the tests set 0).
pub const REDUNDANT: u32 = 1;
/// Datagrams read per drain at most: four rings' worth.
pub const DRAIN_MAX: usize = 4 * RING;
/// The wait on both sockets with peer links, in milliseconds.
pub const PEER_BLOCK_MS: u32 = 25;
/// Bytes of the head buffer (`NGGO|4|<token>|<slot>|`): a longer head is refused.
pub const HEAD_BYTES: usize = 64;
/// Bytes of the canonical prefix buffer (head, tick, k, mask, rate).
pub const PREFIX_BYTES: usize = 192;

/// Stop: the relay stopped this client (NGSTOP).
pub const STOP_RELAY: u32 = 1;
/// Stop: X4's game time moved while the gate waited.
pub const STOP_CLOCK_DRIFT: u32 = 5;
/// Stop: the game window was closed.
pub const STOP_WINDOW_CLOSED: u32 = 6;
/// Stop: no permit within the session's time-out.
pub const STOP_TIMEOUT: u32 = 7;
/// Stop: a socket error other than a time-out.
pub const STOP_SOCKET: u32 = 8;
/// Stop: this client's own proposal changed or could not be sealed.
pub const STOP_OWN_PROPOSAL: u32 = 56;
/// Stop: a permit beyond the window, or for a tick without proposals (LOOKAHEAD_STOP_AHEAD).
pub const STOP_AHEAD: u32 = 102;
/// Stop: two different permits for one tick (LOOKAHEAD_STOP_CONFLICT).
pub const STOP_CONFLICT: u32 = 103;
/// Stop: this client was dropped (LOOKAHEAD_STOP_DROPPED, the protocol 5 number).
pub const STOP_DROPPED: u32 = 193;

/// The permit parser's answer: not ours, malformed, or for a tick already run.
pub const PERMIT_IGNORED: c_int = 0;
/// The permit parser's answer: a different own proposal (stop 56).
pub const PERMIT_OWN_CHANGED: c_int = -1;
/// The permit parser's answer: beyond the window, or proposals before tick 0 (stop 102).
pub const PERMIT_AHEAD: c_int = -2;
/// The permit parser's answer: a different copy of a held permit, or a smaller drop mask (stop 103).
pub const PERMIT_CONFLICT: c_int = -3;
/// The permit parser's answer: a peer copy differs (stop 104, peer links only).
pub const PERMIT_PEER_MISMATCH: c_int = -4;
/// The permit parser's answer: this client is dropped (stop 193).
pub const PERMIT_DROPPED: c_int = -5;
/// The permit parser's answer: a step-rate entry refused (stop 232).
pub const PERMIT_RATE_REFUSED: c_int = -6;

/// One sealed report of the window (C's lookahead_report).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Report {
    /// The tick it reports.
    pub tick: u64,
    /// GetTickCount64 of its last send (0: not sent yet).
    pub sent_ms: u64,
    /// The datagram's length in bytes.
    pub length: usize,
    /// 1 while the slot holds a report.
    pub used: c_int,
    /// The datagram the gate built, 0-terminated.
    pub packet: [c_char; PACKET_BYTES],
    /// The sealed local proposal (hex), 0-terminated.
    pub blob: [c_char; BLOB_ROW_BYTES],
    /// C's tail padding (zeroed with the record).
    pub pad: [u8; 3],
}

impl Report {
    /// An empty slot (C's memset to 0).
    pub const EMPTY: Report = Report {
        tick: 0,
        sent_ms: 0,
        length: 0,
        used: 0,
        packet: [0; PACKET_BYTES],
        blob: [0; BLOB_ROW_BYTES],
        pad: [0; 3],
    };
}

/// One permit held for a tick not run yet (C's lookahead_permit).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Permit {
    /// The tick it permits.
    pub tick: u64,
    /// 1 while the slot holds a permit.
    pub used: c_int,
    /// The slots the relay dropped (bit i = slot i+1).
    pub mask: u32,
    /// Each client's proposal of tick-1-k (hex, 0-terminated; empty for a dropped slot).
    pub blobs: [[c_char; BLOB_ROW_BYTES]; CLIENTS],
}

impl Permit {
    /// An empty slot (C's memset to 0).
    pub const EMPTY: Permit = Permit { tick: 0, used: 0, mask: 0, blobs: [[0; BLOB_ROW_BYTES]; CLIENTS] };
}

/// tick_rate's newest step-rate entry of a permit (C's trate_entry; filled and read by core/tick_rate.h).
#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct RateEntry {
    /// The entry's epoch (0: the permit carried none).
    pub epoch: u64,
    /// The first tick it applies to.
    pub start: u64,
    /// The step rate in steps per second.
    pub hz: u32,
}

/// The own proposal a permit is checked against.
#[derive(Clone, Copy)]
pub enum OwnProposal {
    /// Ticks 0..=k carry no proposals: the empty text.
    Empty,
    /// A hot joiner's unsealed tick: wire's gate_proposal_any (any proposal passes).
    Any,
    /// The blob sealed in this ring slot.
    Sealed(usize),
}
