//! Peer-to-peer input paths, the receiving side: the relay's NGP2PADDR (on the relay socket) into the candidates;
//! the P2P socket's datagrams (NGP2PPING answered with NGP2PPONG, NGP2PPONG a round trip, NGDIR a copy kept as a
//! forwarded one) taken only with the session token, for this slot, from an address the relay named for the sender
//! or the one its answers came from; and the wait that wakes for either socket. A refused datagram is counted.
use x4::Row;
use x4::net::{INVALID_SOCKET, SocketAddress, TimeValue};

use super::c_api::{clients, elapsed_us, own_slot, relay_bytes_queued, relay_socket, session_token};
use super::copies_decode::receive_direct;
use super::heads_encode::{encode_head, usable};
use super::paths_punch::{CANDIDATES, DIRECT_BYTES, armed, send_row};
use super::state::STATE;
use super::types::{CLIENTS, HEAD_BYTES};

/// The P2P datagrams one drain reads at most.
pub const DIRECT_DRAIN_MAX: usize = 32;
/// The wait for either socket, microseconds: the relay socket's own receive time-out (core/gate/thunk_start.h).
pub const WAIT_US: i32 = 25_000;
/// The largest hold a pong reports, microseconds (as the relay's pongs).
pub const HELD_MAX_US: u64 = 1_000_000_000;
/// Bytes of a P2P receive (DIRECT_BYTES as recvfrom's int): a longer datagram is refused.
const RECEIVE_BYTES: i32 = 640;

/// What the wait found.
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum Ready {
    /// Nothing within WAIT_US (as the relay receive's time-out).
    Nothing,
    /// The relay socket: its receive goes on as before.
    Relay,
    /// A P2P datagram is waiting.
    Direct,
}

/// The kinds of P2P datagram, by their first word.
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum Kind {
    /// NGDIR: a proposal sent direct.
    Copy,
    /// NGP2PPING: a probe, answered at once.
    Ping,
    /// NGP2PPONG: the answer to this client's probe.
    Pong,
}

impl Kind {
    /// The datagram's first word.
    pub fn word(self) -> &'static str {
        match self {
            Kind::Copy => "NGDIR",
            Kind::Ping => "NGP2PPING",
            Kind::Pong => "NGP2PPONG",
        }
    }
}

/// A canonical decimal at the start of `text` (no sign, no leading zero, within u64): its value and length.
pub fn decimal(text: &[u8]) -> Option<(u64, usize)> {
    let digits = text.iter().take_while(|c| c.is_ascii_digit()).count();
    if digits == 0 || (digits > 1 && text[0] == b'0') {
        return None;
    }
    let mut value: u64 = 0;
    for &c in &text[..digits] {
        value = value.checked_mul(10)?.checked_add(u64::from(c - b'0'))?;
    }
    Some((value, digits))
}

/// `<decimal>|` at the start of `text`: the value and the rest after the bar.
pub fn field(text: &[u8]) -> Option<(u64, &[u8])> {
    let (value, n) = decimal(text)?;
    if text.get(n) == Some(&b'|') { Some((value, &text[n + 1..])) } else { None }
}

/// A datagram starting with `head` (`<kind>|5|<token>|<this slot>|`) and naming a sender 1..clients other than this
/// slot: (sender, the text after the head, the text after the sender's bar). None: another token or slot, malformed.
pub fn admit<'a>(text: &'a [u8], head: &[u8], clients: u32, own: u32) -> Option<(u32, &'a [u8], &'a [u8])> {
    let rest = text.strip_prefix(head)?;
    let (from, after) = field(rest)?;
    let from = u32::try_from(from).ok().filter(|&f| f >= 1 && f <= clients && f != own)?;
    Some((from, rest, after))
}

/// Whether two addresses are the same IPv4 address and port (the padding left aside).
pub fn same(a: &SocketAddress, b: &SocketAddress) -> bool {
    a.ip() == b.ip() && a.port_number() == b.port_number()
}

/// Whether `source` may speak for a sender: its route, or one of the candidates the relay named (never all zero).
pub fn named_in(source: &SocketAddress, route: &SocketAddress, candidates: &[SocketAddress]) -> bool {
    let zero = SocketAddress::ZERO;
    !same(source, &zero)
        && ((!same(route, &zero) && same(route, source))
            || candidates.iter().any(|c| !same(c, &zero) && same(c, source)))
}

/// A host-order IPv4 address and port from two wire decimals; None past their ranges or for 0.
pub fn address_of(ip: u64, port: u64) -> Option<SocketAddress> {
    let ip = u32::try_from(ip).ok().filter(|&ip| ip != 0)?;
    let port = u16::try_from(port).ok().filter(|&port| port != 0)?;
    Some(SocketAddress::ipv4(ip, port))
}

/// NGP2PADDR's fields after its head, `<n>` then n times `|<slot>,<ip>,<port>,<ip 2>,<port 2>`, into `table` (row
/// slot-1; ip 2 and port 2 are 0 without a second candidate): false when malformed or naming this slot.
pub fn parse_addresses(
    rest: &[u8],
    clients: u32,
    own: u32,
    table: &mut [[SocketAddress; CANDIDATES]; CLIENTS],
) -> bool {
    let Some((n, used)) = decimal(rest) else {
        return false;
    };
    let mut at = &rest[used..];
    for _ in 0..n {
        let Some(mut cursor) = at.strip_prefix(b"|") else {
            return false;
        };
        let mut values = [0u64; 5];
        for (k, value) in values.iter_mut().enumerate() {
            let Some((v, used)) = decimal(cursor) else {
                return false;
            };
            *value = v;
            cursor = &cursor[used..];
            if k < 4 {
                let Some(tail) = cursor.strip_prefix(b",") else {
                    return false;
                };
                cursor = tail;
            }
        }
        at = cursor;
        let [slot, ip, port, ip2, port2] = values;
        if slot == 0 || slot > u64::from(clients) || slot == u64::from(own) {
            return false;
        }
        let Some(first) = address_of(ip, port) else {
            return false;
        };
        let second = if ip2 == 0 && port2 == 0 { Some(SocketAddress::ZERO) } else { address_of(ip2, port2) };
        let Some(second) = second else {
            return false;
        };
        table[(slot - 1) as usize] = [first, second];
    }
    at.is_empty()
}

/// The relay's NGP2PADDR|5|<token>|<this slot>|...: every other slot's candidates (one not named has none from now
/// on; a changed one forgets its route). Malformed: refused and ignored.
pub fn receive_addresses(text: &[u8]) {
    if !armed() {
        return;
    }
    let mut head = [0u8; HEAD_BYTES];
    let h = encode_head("NGP2PADDR", &mut head);
    let Some(head) = usable(&head, h) else {
        return;
    };
    let Some(rest) = text.strip_prefix(head) else {
        return;
    };
    let mut table = [[SocketAddress::ZERO; CANDIDATES]; CLIENTS];
    if !parse_addresses(rest, clients(), own_slot(), &mut table) {
        STATE.p2p_refused.bump();
        return;
    }
    for (i, row) in table.iter().enumerate() {
        if STATE.p2p_candidates.at(i) != *row {
            STATE.p2p_candidates.set_at(i, *row);
            STATE.p2p_routes.set_at(i, SocketAddress::ZERO);
            STATE.p2p_answered_ms.set_at(i, 0);
        }
    }
    STATE.p2p_told.set(1);
}

/// Every P2P datagram already queued, at most DIRECT_DRAIN_MAX, never blocking: 0, or a copy's stop reason.
pub fn drain_direct() -> u32 {
    let sock = STATE.p2p_socket.get();
    if !armed() || sock == INVALID_SOCKET {
        return 0;
    }
    let mut buffer = [0u8; DIRECT_BYTES];
    for _ in 0..DIRECT_DRAIN_MAX {
        let mut queued: u32 = 0;
        if x4::net::bytes_queued(sock, &mut queued) != 0 {
            return 0;
        }
        let now = x4::os::performance_counter();
        if queued == 0 {
            STATE.p2p_empty_qpc.set(now);
            return 0;
        }
        let mut source = SocketAddress::ZERO;
        let mut length = 16;
        let count = x4::net::recv_from(sock, &mut buffer, RECEIVE_BYTES, &mut source, &mut length);
        // an error (a peer's port that refused a probe, a datagram past the buffer) is no datagram
        let Ok(count) = usize::try_from(count) else {
            continue;
        };
        let held = elapsed_us(STATE.p2p_empty_qpc.get(), now);
        let reason = read_direct(&buffer[..count], &source, held, now);
        if reason != 0 {
            return reason;
        }
    }
    0
}

/// One P2P datagram from `source`, read `held_us` after it may have arrived: 0, or a copy's stop reason.
fn read_direct(text: &[u8], source: &SocketAddress, held_us: u64, now_qpc: i64) -> u32 {
    if text.contains(&0) {
        STATE.p2p_refused.bump();
        return 0;
    }
    for kind in [Kind::Copy, Kind::Ping, Kind::Pong] {
        let mut head = [0u8; HEAD_BYTES];
        let h = encode_head(kind.word(), &mut head);
        let Some(head) = usable(&head, h) else {
            continue;
        };
        if !text.starts_with(head) {
            continue;
        }
        let Some((from, rest, after)) = admit(text, head, clients(), own_slot()) else {
            break;
        };
        let i = (from - 1) as usize;
        if !named_in(source, &STATE.p2p_routes.at(i), &STATE.p2p_candidates.at(i)) {
            break;
        }
        return match kind {
            Kind::Copy => receive_direct(rest),
            Kind::Ping => answer(i, after, source, held_us),
            Kind::Pong => take_answer(i, after, source, held_us, now_qpc),
        };
    }
    STATE.p2p_refused.bump();
    0
}

/// NGP2PPING's `<nonce>`: NGP2PPONG|5|<token>|<sender>|<this slot>|<nonce>|<held us> back to the source, which
/// becomes the sender's route when it had none. Always 0.
fn answer(i: usize, after: &[u8], source: &SocketAddress, held_us: u64) -> u32 {
    let nonce = match decimal(after) {
        Some((nonce, n)) if n == after.len() => nonce,
        _ => {
            STATE.p2p_refused.bump();
            return 0;
        }
    };
    if same(&STATE.p2p_routes.at(i), &SocketAddress::ZERO) {
        STATE.p2p_routes.set_at(i, *source);
    }
    let mut out = [0u8; 160];
    let n = {
        let mut row = Row::begin(&mut out);
        row.append_text("NGP2PPONG|5|").append_ctext(session_token()).append_text("|");
        row.append_u64(i as u64 + 1).append_text("|").append_uint(own_slot()).append_text("|");
        row.append_u64(nonce).append_text("|").append_u64(held_us.min(HELD_MAX_US));
        row.length()
    };
    send_row(STATE.p2p_socket.get(), &out, n, source);
    0
}

/// NGP2PPONG's `<nonce>|<held us>`: the answer to this client's newest probe to that slot is one round-trip sample
/// (both ends' holds kept beside it), the slot is direct from now and its route is the source. Always 0.
fn take_answer(i: usize, after: &[u8], source: &SocketAddress, held_us: u64, now_qpc: i64) -> u32 {
    let Some((nonce, rest)) = field(after) else {
        STATE.p2p_refused.bump();
        return 0;
    };
    let peer_held = match decimal(rest) {
        Some((held, n)) if n == rest.len() => held,
        _ => {
            STATE.p2p_refused.bump();
            return 0;
        }
    };
    if nonce == 0 || nonce != STATE.p2p_nonces.at(i) {
        return 0; // an older probe's answer, or a second copy of one: no sample
    }
    STATE.p2p_nonces.set_at(i, 0);
    let rtt = elapsed_us(STATE.p2p_probe_qpc.at(i), now_qpc).max(1);
    STATE.p2p_rtt_us.set_at(i, rtt);
    STATE.p2p_held_us.set_at(i, peer_held.min(HELD_MAX_US).saturating_add(held_us).min(rtt));
    STATE.p2p_answered_ms.set_at(i, x4::net::tick_count_ms().max(1));
    STATE.p2p_routes.set_at(i, *source);
    0
}

/// Waits up to WAIT_US for the relay socket or the P2P socket. Ready::Relay at once when direct paths are off (the
/// caller's blocking receive then waits as before) and when the relay socket holds an error (its receive says it).
pub fn wait_either() -> Ready {
    let sock = STATE.p2p_socket.get();
    if !armed() || sock == INVALID_SOCKET {
        return Ready::Relay;
    }
    let wait = TimeValue { seconds: 0, microseconds: WAIT_US };
    let readable = x4::net::wait_readable(0, &[relay_socket(), sock], &wait);
    if readable == 0 {
        return Ready::Nothing;
    }
    if readable < 0 {
        return Ready::Relay;
    }
    let mut queued: u32 = 0;
    if x4::net::bytes_queued(sock, &mut queued) == 0 && queued > 0 {
        return Ready::Direct;
    }
    let mut relay_queued: u32 = 0;
    if relay_bytes_queued(&mut relay_queued) == 0 && relay_queued > 0 {
        return Ready::Relay;
    }
    let now = TimeValue { seconds: 0, microseconds: 0 };
    if x4::net::wait_readable(0, &[sock], &now) > 0 {
        // readable with nothing queued: an error waits on the P2P socket (a probed port refused); read it off
        let mut buffer = [0u8; 16];
        let mut source = SocketAddress::ZERO;
        let mut length = 16;
        x4::net::recv_from(sock, &mut buffer, 16, &mut source, &mut length);
        return Ready::Nothing;
    }
    Ready::Relay
}

/// The copy rule's admission: a copy must name this slot under the session token, from a sender the relay named.
#[test]
fn spoofed_replayed_and_wrong_key_datagrams_are_refused() {
    let head = b"NGDIR|5|tok|3|";
    assert_eq!(admit(b"NGDIR|5|tok|3|2|40|ab", head, 3, 3), Some((2, &b"2|40|ab"[..], &b"40|ab"[..])));
    assert_eq!(admit(b"NGDIR|5|bad|3|2|40|ab", head, 3, 3), None); // another token (key)
    assert_eq!(admit(b"NGDIR|5|tok|1|2|40|ab", head, 3, 3), None); // for another slot
    assert_eq!(admit(b"NGDIR|5|tok|3|3|40|ab", head, 3, 3), None); // from this slot itself
    assert_eq!(admit(b"NGDIR|5|tok|3|4|40|ab", head, 3, 3), None); // no such slot
    assert_eq!(admit(b"NGDIR|5|tok|3|02|40|ab", head, 3, 3), None); // not canonical
    let peer = SocketAddress::ipv4(0x0a00_0005, 4000);
    let lan = SocketAddress::ipv4(0xc0a8_0105, 4000);
    let spoof = SocketAddress::ipv4(0x0a00_0006, 4000);
    let zero = SocketAddress::ZERO;
    assert!(named_in(&peer, &zero, &[peer, zero]));
    assert!(named_in(&lan, &zero, &[peer, lan]));
    assert!(!named_in(&spoof, &zero, &[peer, lan])); // a source the relay did not name
    assert!(!named_in(&SocketAddress::ipv4(0x0a00_0005, 4001), &zero, &[peer, zero])); // another port
    assert!(!named_in(&zero, &zero, &[zero, zero]));
    assert!(named_in(&spoof, &spoof, &[peer, lan])); // the route its answers came from
}

/// NGP2PADDR's table: candidates by slot, a second one optional, this slot and malformed tables refused.
#[test]
fn the_relays_table_is_parsed_exactly() {
    let mut t = [[SocketAddress::ZERO; CANDIDATES]; CLIENTS];
    assert!(parse_addresses(b"2|2,167772165,4000,3232235781,4001|3,2130706433,5000,0,0", 3, 1, &mut t));
    assert_eq!(t[1], [SocketAddress::ipv4(0x0a00_0005, 4000), SocketAddress::ipv4(0xc0a8_0105, 4001)]);
    assert_eq!(t[2], [SocketAddress::ipv4(0x7f00_0001, 5000), SocketAddress::ZERO]);
    assert_eq!(t[0], [SocketAddress::ZERO; CANDIDATES]);
    let mut u = [[SocketAddress::ZERO; CANDIDATES]; CLIENTS];
    assert!(parse_addresses(b"0", 3, 1, &mut u));
    for bad in [
        &b"1|1,167772165,4000,0,0"[..], // this slot
        b"1|4,167772165,4000,0,0",      // no such slot
        b"1|2,0,4000,0,0",              // no address
        b"1|2,167772165,70000,0,0",     // no port
        b"1|2,167772165,4000,5,0",      // half a second candidate
        b"2|2,167772165,4000,0,0",      // fewer entries than named
        b"1|2,167772165,4000,0,0|",     // a tail
        b"1|2,167772165,4000,0",        // a field short
        b"01|2,167772165,4000,0,0",     // not canonical
    ] {
        assert!(!parse_addresses(bad, 3, 1, &mut u), "{:?}", core::str::from_utf8(bad));
    }
}

/// The wire's decimals: canonical only, within u64.
#[test]
fn decimals_are_canonical() {
    assert_eq!(decimal(b"0"), Some((0, 1)));
    assert_eq!(decimal(b"120|x"), Some((120, 3)));
    assert_eq!(decimal(b"012"), None);
    assert_eq!(decimal(b"|1"), None);
    assert_eq!(decimal(b"18446744073709551616"), None);
    assert_eq!(field(b"7|rest"), Some((7, &b"rest"[..])));
    assert_eq!(field(b"7"), None);
}
