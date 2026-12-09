//! The NAT core's sizes, kinds and records. Every record is the caller's (peer.h's `peer_traversal`, the tests',
//! nat_net.h's): the core keeps nothing of its own. Field order and types are C's (the tests poke the records).
use core::ffi::{CStr, c_char, c_int, c_uint};

use x4::CText;

/// Slots 1..8 (NAT_PEERS_MAX, = GATE_CLIENTS_MAX).
pub const PEERS_MAX: u32 = 8;
/// Candidates kept per peer (NAT_CANDIDATES_MAX).
pub const CANDIDATES_MAX: u32 = 6;
/// Rendezvous requests are padded to exactly this many bytes; replies are never larger (NAT_REQUEST_MIN).
pub const REQUEST_MIN: usize = 256;
/// The largest NGNAT datagram built or accepted (NAT_DATAGRAM_MAX).
pub const DATAGRAM_MAX: usize = 512;
/// The most '|' fields a datagram may have (NAT_FIELDS_MAX).
pub const FIELDS_MAX: u32 = 20;
/// Outstanding probe nonces per peer, a ring (NAT_NONCES).
pub const NONCES: u32 = 32;
/// Received probe nonces per peer, the replay ring (NAT_SEEN).
pub const SEEN: u32 = 32;
/// Addresses that delivered authenticated messages per peer, a ring (NAT_VALID).
pub const VALID: u32 = 4;
/// The largest seq a relay reply may name.
pub const SEQ_MAX: u64 = 999_999_999_999_999;

/// Path answer: still trying, use the relay meanwhile (NAT_PATH_PENDING).
pub const PATH_PENDING: c_int = 0;
/// Path answer: direct, to the address given (NAT_PATH_DIRECT).
pub const PATH_DIRECT: c_int = 1;
/// Path answer: unreachable, use the relay (NAT_PATH_RELAY).
pub const PATH_RELAY: c_int = 2;
/// Own mapping not known (NAT_MAP_UNKNOWN).
pub const MAP_UNKNOWN: c_uint = 0;
/// No NAT: the relay saw the LAN address (NAT_MAP_OPEN).
pub const MAP_OPEN: c_uint = 1;
/// Endpoint-independent mapping (NAT_MAP_EIM).
pub const MAP_EIM: c_uint = 2;
/// Endpoint-dependent mapping (NAT_MAP_EDM).
pub const MAP_EDM: c_uint = 3;
/// Own filtering not known (NAT_FILTER_UNKNOWN).
pub const FILTER_UNKNOWN: c_uint = 0;
/// Filtering independent of the port (NAT_FILTER_OPEN).
pub const FILTER_OPEN: c_uint = 1;
/// Port-dependent filtering (NAT_FILTER_PORT).
pub const FILTER_PORT: c_uint = 2;
/// Candidate kind: peer-reflexive, learned from a probe (NAT_CAND_PRFLX).
pub const CAND_PRFLX: c_uint = 1;
/// Candidate kind: the public address the relay saw (NAT_CAND_PUBLIC).
pub const CAND_PUBLIC: c_uint = 2;
/// Candidate kind: a port mapping's address (NAT_CAND_MAPPED).
pub const CAND_MAPPED: c_uint = 3;
/// Candidate kind: the LAN address (NAT_CAND_LAN).
pub const CAND_LAN: c_uint = 4;
/// Peer state: nothing yet (NAT_PEER_OFF).
pub const PEER_OFF: c_uint = 0;
/// Peer state: asking the relay for its candidates (NAT_PEER_ASKING).
pub const PEER_ASKING: c_uint = 1;
/// Peer state: punching (NAT_PEER_PROBING).
pub const PEER_PROBING: c_uint = 2;
/// Peer state: a direct path answered a nonce (NAT_PEER_DIRECT).
pub const PEER_DIRECT: c_uint = 3;
/// Peer state: use the relay (NAT_PEER_RELAY).
pub const PEER_RELAY: c_uint = 4;

/// The mapping names on the wire, by NAT_MAP_* (C's nat_mapping_names).
pub const MAPPING_NAMES: [&CStr; 4] = [c"unknown", c"open", c"eim", c"edm"];
/// The filtering names on the wire, by NAT_FILTER_* (C's nat_filter_names).
pub const FILTER_NAMES: [&CStr; 3] = [c"unknown", c"open", c"port"];

/// An IPv4 address and port in host byte order; ip 0 = none (C's nat_addr).
#[repr(C)]
#[derive(Clone, Copy, Default, PartialEq, Eq)]
pub struct Addr {
    /// The address.
    pub ip: u32,
    /// The port.
    pub port: u16,
}

impl Addr {
    /// None (C's `(nat_addr){0, 0}`).
    pub const NONE: Addr = Addr { ip: 0, port: 0 };
}

/// The caller's configuration (C's nat_config).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Config {
    /// Own slot 1..clients.
    pub slot: c_uint,
    /// Clients 2..8.
    pub clients: c_uint,
    /// The session token (32 lowercase hex, 0-terminated); keys the rendezvous MAC.
    pub token: [c_char; 33],
    /// Random per process start (the caller's OS random source).
    pub instance: [u8; 8],
    /// The relay's rendezvous ports P and P+1.
    pub server: [Addr; 2],
    /// Own local address:port of the link socket, or none.
    pub lan: Addr,
    /// External address:port from PCP/NAT-PMP/UPnP, or none.
    pub mapped: Addr,
    /// Bit k: find a path to slot k (0: every other slot).
    pub want: c_uint,
    /// Publish lan (the relay passes it only to peers with the same public IP).
    pub share_lan: c_int,
    /// Tests only: 127/8 candidates.
    pub allow_loopback: c_int,
    /// HELLO period while not registered, in ms.
    pub hello_ms: u32,
    /// The longest classification, in ms.
    pub classify_ms: u32,
    /// ASK period, in ms.
    pub ask_ms: u32,
    /// The longest wait for the relay or a peer's registration, in ms.
    pub ask_timeout_ms: u32,
    /// PROBE period, in ms.
    pub probe_ms: u32,
    /// The longest punch, in ms.
    pub punch_ms: u32,
    /// How long better candidates may take over after the first path, in ms.
    pub upgrade_ms: u32,
    /// Keep-alive period, in ms.
    pub keepalive_ms: u32,
    /// Keep-alive period of a quiet path, in ms.
    pub keepalive_fast_ms: u32,
    /// A path silent this long is lost, in ms.
    pub dead_ms: u32,
    /// Wait before asking again after RELAY, in ms.
    pub retry_ms: u32,
    /// HELLO period once registered, in ms.
    pub refresh_ms: u32,
    /// RELAY becomes final after this many attempts.
    pub attempts_max: c_uint,
}

/// One address a peer may be reached at (C's nat_candidate).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Candidate {
    /// The address.
    pub addr: Addr,
    /// NAT_CAND_* (rising preference).
    pub kind: c_uint,
    /// 1 once a nonce came back over it.
    pub confirmed: c_int,
}

/// A probe nonce sent and when (C's anonymous `out` record).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Sent {
    /// The nonce (0: answered or free).
    pub nonce: u64,
    /// `now` when it was sent, in ms.
    pub sent: u64,
}

/// One other slot's traversal (C's nat_peer).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Peer {
    /// NAT_PEER_*.
    pub state: c_uint,
    /// Rendezvous or punch attempts since the last direct path.
    pub attempts: c_uint,
    /// The peer's mapping (NAT_MAP_*).
    pub mapping: c_uint,
    /// The peer's filtering (NAT_FILTER_*).
    pub filter: c_uint,
    /// Candidates held.
    pub ncand: c_uint,
    /// Valid addresses held.
    pub nvalid: c_uint,
    /// 1 once DIRECT or RELAY was decided.
    pub decided: c_int,
    /// 1 once the pair key arrived.
    pub keyed: c_int,
    /// The candidate of the path, -1 none.
    pub selected: c_int,
    /// When the current ASK round began.
    pub ask_since: u64,
    /// When the next ASK goes out.
    pub next_ask: u64,
    /// When the punch gives up.
    pub punch_until: u64,
    /// When the next PROBE round goes out.
    pub next_probe: u64,
    /// The end of the upgrade window.
    pub upgrade_until: u64,
    /// When the path was last heard.
    pub last_heard: u64,
    /// When the next keep-alive goes out.
    pub next_keepalive: u64,
    /// When RELAY asks again (UINT64_MAX: final).
    pub retry_at: u64,
    /// When the path became direct.
    pub direct_since: u64,
    /// The peer's instance.
    pub instance: [u8; 8],
    /// The pair key from the relay.
    pub key: [u8; 16],
    /// The candidates, in the order they came.
    pub cand: [Candidate; CANDIDATES_MAX as usize],
    /// The direct path.
    pub path: Addr,
    /// Addresses that delivered authenticated messages (a ring).
    pub valid: [Addr; VALID as usize],
    /// The probe nonces sent (a ring).
    pub out: [Sent; NONCES as usize],
    /// The probe nonces received (the replay ring).
    pub seen: [u64; SEEN as usize],
    /// The next slot of `out`.
    pub out_next: c_uint,
    /// The next slot of `seen`.
    pub seen_next: c_uint,
    /// The next slot of `valid` once full.
    pub nvalid_next: c_uint,
    /// The last round trip, in ms.
    pub rtt_ms: u32,
    /// Probes sent.
    pub probes_sent: u64,
    /// Acknowledgements received.
    pub acks_received: u64,
    /// Direct paths lost.
    pub paths_lost: u64,
    /// Why the state is what it is (a static text, or NULL).
    pub reason: CText,
}

/// The whole traversal state (C's nat_core), the caller's record.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Core {
    /// The configuration taken at init.
    pub cfg: Config,
    /// Own instance as 16 lowercase hex.
    pub instance_hex: [c_char; 17],
    /// The rendezvous key: HMAC(token, "NGNAT|1|rendezvous").
    pub rkey: [u8; 32],
    /// The last request's sequence number.
    pub seq: u64,
    /// Nonces made so far.
    pub nonce_counter: u64,
    /// The first poll's time.
    pub start_ms: u64,
    /// When the next HELLO goes out.
    pub next_hello: u64,
    /// When classification ends at the latest.
    pub classify_until: u64,
    /// The seq of the first classified HELLO (registration needs a SEEN for it or later).
    pub final_hello_seq: u64,
    /// What the relay saw of this socket at P and P+1.
    pub seen: [Addr; 2],
    /// 1 once `seen` of that port is known.
    pub seen_ok: [c_int; 2],
    /// 1 when FSEEN arrived from P+1.
    pub ftest_ok: c_int,
    /// 1 once a HELLO went to P+1.
    pub alt_contacted: c_int,
    /// 1 once mapping and filtering are decided.
    pub classified: c_int,
    /// 1 once the relay acknowledged the classified HELLO.
    pub registered: c_int,
    /// 1 when refused at init or closed.
    pub closed: c_int,
    /// 1 after the first poll.
    pub started: c_int,
    /// Own mapping (NAT_MAP_*).
    pub mapping: c_uint,
    /// Own filtering (NAT_FILTER_*).
    pub filter: c_uint,
    /// The other slots, by slot (index 0 unused).
    pub peer: [Peer; PEERS_MAX as usize + 1],
}

/// A message being built (C's nat_msg).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Msg {
    /// The text, 0-terminated.
    pub data: [c_char; DATAGRAM_MAX + 1],
    /// Its length.
    pub length: usize,
    /// 1 once something did not fit.
    pub bad: c_int,
}

impl Msg {
    /// An empty message (C's uninitialised local: every byte is written before it is read).
    pub const EMPTY: Msg = Msg { data: [0; DATAGRAM_MAX + 1], length: 0, bad: 0 };
}
