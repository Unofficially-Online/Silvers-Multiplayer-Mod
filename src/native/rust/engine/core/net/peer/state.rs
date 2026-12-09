//! What the peer links keep. The main thread (the gate's waits) writes and reads everything, except: the window
//! (configured on the UI thread before the start) and the socket (closed from any thread by an atomic swap).
use core::ffi::c_char;
use core::sync::atomic::AtomicU64;

use x4::Cell;
use x4::net::{INVALID_SOCKET, SocketAddress};

use crate::core::net::wire_crypto::{Key, Tx};

use super::types::{CLIENTS, DATAGRAM_BYTES, Entry, LINKS_OFF, RING_SLOTS};

/// The module's state.
#[repr(C, align(16))]
pub struct State {
    /// The apply ticks' records, slot tick % RING (find_entry; tests read them).
    pub entries: Cell<[Entry; RING_SLOTS]>,
    /// The peer window m, -1 off (set_window, UI thread before the start; kept over resets).
    pub window: Cell<i32>,
    /// The link state, LINKS_* (reset, answers, open, sealed).
    pub links: Cell<u32>,
    /// Bit slot-1 per peer with a decided direct route (resolve_routes).
    pub routed: Cell<u32>,
    /// Bit slot-1 per peer whose route the NAT module still decides (answers, resolve_routes).
    pub pending: Cell<u32>,
    /// The peer socket, INVALID_SOCKET while none (open_socket; close swaps it from any thread).
    pub socket: AtomicU64,
    /// The relay's address, where the relay connection goes (open_socket).
    pub relay: Cell<SocketAddress>,
    /// Each peer's direct route (resolve_routes).
    pub routes: Cell<[SocketAddress; CLIENTS]>,
    /// Each peer's address as the relay saw it (answers).
    pub advertised: Cell<[SocketAddress; CLIENTS]>,
    /// F: the newest tick whose permit and every earlier one arrived (verify_permit).
    pub final_tick: Cell<u64>,
    /// The relay's last tick of the session (answers).
    pub last_tick: Cell<u64>,
    /// GetTickCount64 of the last NGPHELLO (write_hello).
    pub hello_ms: Cell<u64>,
    /// 1 once an NGPHELLO went out (write_hello).
    pub hello_sent: Cell<i32>,
    /// Records sent to peers (one per sendto).
    pub sent: Cell<u64>,
    /// Peer records held.
    pub received: Cell<u64>,
    /// Datagrams dropped.
    pub dropped: Cell<u64>,
    /// Identical copies of held records.
    pub duplicates: Cell<u64>,
    /// Records for ticks already final and gone from the ring.
    pub stale: Cell<u64>,
    /// Ticks run on peer records.
    pub runs: Cell<u64>,
    /// Ticks whose records were all held before the permit.
    pub first: Cell<u64>,
    /// Ticks whose permit came first.
    pub relay_first: Cell<u64>,
    /// Microseconds the records led their permits, summed (status only).
    pub lead_us: Cell<u64>,
    /// The farthest a tick ran past F.
    pub behind_max: Cell<u64>,
    /// Peers the NAT module found unreachable.
    pub unreachable: Cell<u64>,
    /// The received or sealed peer datagram (drain, seals; tests read it).
    pub scratch: Cell<[c_char; DATAGRAM_BYTES]>,
    /// The opened stub-path record or a relay answer, 0-terminated.
    pub plain: Cell<[u8; DATAGRAM_BYTES]>,
    /// This slot's sending stream under the group key (keys_ready; wiped by reset).
    pub wc_tx: Cell<Tx>,
    /// Every slot's key under the group key (keys_ready; wiped by reset; tests read them).
    pub wc_keys: Cell<[Key; CLIENTS]>,
    /// 1 once the group keys were derived.
    pub wc_ready: Cell<i32>,
    /// Records authentic under the group key but with a wrong signature or field.
    pub forged: Cell<u64>,
}

/// An empty stream (C's zeroed static).
const TX_ZERO: Tx = Tx { k: Key::ZERO, next: 0 };

/// The one state.
pub static STATE: State = State {
    entries: Cell::new([Entry::EMPTY; RING_SLOTS]),
    window: Cell::new(-1),
    links: Cell::new(LINKS_OFF),
    routed: Cell::new(0),
    pending: Cell::new(0),
    socket: AtomicU64::new(INVALID_SOCKET as u64),
    relay: Cell::new(SocketAddress::ZERO),
    routes: Cell::new([SocketAddress::ZERO; CLIENTS]),
    advertised: Cell::new([SocketAddress::ZERO; CLIENTS]),
    final_tick: Cell::new(0),
    last_tick: Cell::new(0),
    hello_ms: Cell::new(0),
    hello_sent: Cell::new(0),
    sent: Cell::new(0),
    received: Cell::new(0),
    dropped: Cell::new(0),
    duplicates: Cell::new(0),
    stale: Cell::new(0),
    runs: Cell::new(0),
    first: Cell::new(0),
    relay_first: Cell::new(0),
    lead_us: Cell::new(0),
    behind_max: Cell::new(0),
    unreachable: Cell::new(0),
    scratch: Cell::new([0; DATAGRAM_BYTES]),
    plain: Cell::new([0; DATAGRAM_BYTES]),
    wc_tx: Cell::new(TX_ZERO),
    wc_keys: Cell::new([Key::ZERO; CLIENTS]),
    wc_ready: Cell::new(0),
    forged: Cell::new(0),
};
