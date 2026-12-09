//! What the C unit sees of the peer links while C code still reads them (tools/dev/rust_shell.py), and one import
//! per gate global and neighbour call: the gate's session and stats, the wire crypto's record, the lookahead's
//! decimals, the wire's blob check and inputs, and the kept C part's NAT and crypto modules (peer/c_stubs.h,
//! peer/c_traversal.h: tables tests replace, the NAT traversal core's glue).
use x4::CText;
use x4::c::{Word, c_char, c_int, c_uint, cstr_bounded, flag, slice, slice_mut};
use x4::net::{Socket, SocketAddress};

use crate::core::net::wire::BLOB_ROW_BYTES;
use crate::core::net::wire_crypto::{KEY_BYTES, Key, SID_BYTES};

use super::answers_decode::decode_address;
use super::datagrams_read::{block, poll};
use super::permits_verify::{holds, resend_from, take, verify_permit};
use super::records_decode::decode_datagram;
use super::records_encode::send_sealed;
use super::socket_arm::{close, send_to_peer};
use super::state::STATE;
use super::status_write::write_status;
use super::types::{
    CLIENTS, DATAGRAM_BYTES, DATAGRAM_MAX, Entry, HELLO_MS, LINKS_ACTIVE, LINKS_FAILED, LINKS_HELLO,
    LINKS_OFF, LINKS_REFUSED, RING, SIGNATURE_HEX_MAX, STOP_EQUIVOCATION, STOP_MISMATCH, VERSION,
};
use super::window_set::{is_on, is_window_ok, set_window};
use super::{entries_find, reset};

/// Stop: another copy of a final permit (lookahead.h's LOOKAHEAD_STOP_CONFLICT; the Rust name differs, S30).
pub const STOP_PERMIT_CONFLICT: u32 = 103;

/// peer_entry_at for the tests: the entry's address in the ring, or NULL.
fn entry_at_c(tick: u64, create: c_int) -> *mut Entry {
    match entries_find::find_entry(tick, create != 0) {
        Some(slot) => STATE.entries.as_ptr().cast::<Entry>().wrapping_add(slot),
        None => core::ptr::null_mut(),
    }
}

/// peer_sealed for C (lookahead.h passes its sealed blob, a C string).
fn sealed_c(tick: u64, blob: *const c_char) -> c_uint {
    send_sealed(tick, x4::c::cstr(blob).expect("blob"))
}

/// peer_block for C: the drain's reason through `reason` (lookahead.h passes its local).
fn block_c(ms: c_uint, reason: *mut c_uint) -> c_int {
    let word = Word::from_c(reason).expect("reason");
    let mut got = 0;
    let ready = block(ms, &mut got);
    word.set(got);
    ready
}

/// peer_permit for C: the permit's blobs, `wire_clients` rows of 481 bytes, each read up to its 0.
fn permit_c(tick: u64, blobs: *mut [c_char; BLOB_ROW_BYTES]) -> c_int {
    let n = (clients() as usize).min(CLIENTS);
    let rows = slice(blobs.cast_const(), if is_on() { n } else { 0 });
    let mut texts: [&[u8]; CLIENTS] = [&[]; CLIENTS];
    for (text, row) in texts.iter_mut().zip(rows) {
        *text = cstr_bounded(row.as_ptr(), BLOB_ROW_BYTES).expect("blob");
    }
    verify_permit(tick, &texts[..n])
}

/// peer_datagram for the tests: `n` bytes from `from`.
fn datagram_c(data: *const c_char, n: usize, from: *const SocketAddress) -> c_uint {
    let from = x4::c::refer(from).expect("from");
    decode_datagram(slice(data.cast::<u8>(), n), from)
}

/// peer_parse_address for the tests: `out` written only when well-formed.
fn parse_address_c(s: *const c_char, n: usize, out: *mut SocketAddress) -> c_int {
    match decode_address(slice(s.cast::<u8>(), n)) {
        Some(address) => {
            x4::c::put(out, address);
            1
        }
        None => 0,
    }
}

/// peer_send for the kept C part (the NAT core's datagrams): `length` bytes of `data` to `to`.
fn send_c(to: *const SocketAddress, data: *const c_char, length: usize) {
    send_to_peer(x4::c::refer(to).expect("to"), slice(data.cast::<u8>(), length), length);
}

/// peer_status for C: C's snprintf needs a buffer when the capacity is not 0.
fn status_c(out: *mut c_char, capacity: usize) -> c_int {
    assert!(!out.is_null() || capacity == 0, "peer_status: out");
    let mut row = x4::Row::begin_c(out, capacity);
    write_status(&mut row, capacity)
}

/// The scratch datagram buffer (C's peer_scratch, which the tests read) as bytes.
pub fn scratch_bytes() -> &'static mut [u8] {
    slice_mut(STATE.scratch.as_ptr().cast::<u8>(), DATAGRAM_BYTES)
}

/// lookahead_decimal of the start of `s`: the digits used; `out` set only when there were some.
pub fn decode_decimal(s: &[u8], out: &mut u64) -> usize {
    decimal_c(s.as_ptr().cast(), s.len(), out)
}

/// gate_blob_span of a hex text: even length, at most 480 characters, lowercase hex only.
pub fn blob_span(text: &[u8]) -> bool {
    blob_span_c(text.as_ptr().cast(), text.len()) != 0
}

/// Copies player `i`'s 0-terminated blob row to the gate's inputs (C's memcpy of strlen + 1 bytes).
pub fn input_copy(i: u32, row: &[u8; BLOB_ROW_BYTES]) {
    input_copy_c(i, row.as_ptr().cast());
}

/// The wire crypto is armed (wcg.armed).
pub fn crypto_armed() -> bool {
    wcg_armed_c() != 0
}

/// The wire crypto's handshake is established (wcg.established).
pub fn crypto_established() -> bool {
    wcg_established_c() != 0
}

/// The wire crypto holds the roster (wcg.keyed).
pub fn crypto_keyed() -> bool {
    wcg_keyed_c() != 0
}

/// The wire crypto's group key (wcg.group).
pub fn crypto_group() -> [u8; KEY_BYTES] {
    let mut group = [0u8; KEY_BYTES];
    group.copy_from_slice(slice(wcg_group_c(), KEY_BYTES));
    group
}

/// The session id (wcg.sid).
pub fn crypto_sid() -> [u8; SID_BYTES] {
    let mut sid = [0u8; SID_BYTES];
    sid.copy_from_slice(slice(wcg_sid_c(), SID_BYTES));
    sid
}

/// Every player's Ed25519 public key (wcg.roster).
pub fn crypto_roster() -> [[u8; KEY_BYTES]; CLIENTS] {
    let mut roster = [[0u8; KEY_BYTES]; CLIENTS];
    let bytes = slice(wcg_roster_c(), KEY_BYTES * CLIENTS);
    for (key, from) in roster.iter_mut().zip(bytes.chunks_exact(KEY_BYTES)) {
        key.copy_from_slice(from);
    }
    roster
}

/// This player's Ed25519 secret key (wcg.hs.sign_sk); the caller wipes its copy.
pub fn crypto_sign_secret() -> [u8; 64] {
    let mut secret = [0u8; 64];
    secret.copy_from_slice(slice(wcg_sign_sk_c(), 64));
    secret
}

/// gate_wire_send of the relay datagram `data`.
pub fn wire_send(data: &[u8]) {
    wire_send_c(data.as_ptr().cast(), data.len());
}

/// peer_nat->route(peer socket, slot, &peer_advertised[slot - 1], route): 1 routed, 0 unreachable, -1 pending.
pub fn nat_route(socket: Socket, slot: u32, route: &mut SocketAddress) -> c_int {
    let advertised = STATE.advertised.as_ptr().cast::<SocketAddress>().wrapping_add((slot - 1) as usize);
    nat_route_c(socket, slot, advertised, route)
}

/// peer_nat->datagram(peer socket, from, data): true when the NAT module consumed it.
pub fn nat_datagram(from: &SocketAddress, data: &[u8]) -> bool {
    nat_datagram_c(super::socket_arm::socket(), from, data.as_ptr().cast(), data.len()) != 0
}

/// peer_nat is the NAT traversal module.
pub fn nat_is_traversal() -> bool {
    nat_is_traversal_c() != 0
}

/// peer_crypto->open of `sealed` into the plain buffer (capacity 2048): the plain length, 0 = drop.
pub fn crypto_open(sealed: &[u8]) -> usize {
    let plain = STATE.plain.as_ptr().cast::<c_char>();
    crypto_open_c(sealed.as_ptr().cast(), sealed.len(), plain, DATAGRAM_BYTES)
}

/// peer_crypto->seal of `plain` into the scratch buffer (capacity 2048): the sealed length, 0 = do not send.
pub fn crypto_seal(plain: &[u8]) -> usize {
    crypto_seal_c(plain.as_ptr().cast(), plain.len(), STATE.scratch.as_ptr().cast(), DATAGRAM_BYTES)
}

/// peer_crypto->sign of `record` into `signature` (its whole size as the capacity): true signed.
pub fn crypto_sign(record: &[u8], signature: &mut [u8]) -> bool {
    crypto_sign_c(record.as_ptr().cast(), record.len(), signature.as_mut_ptr().cast(), signature.len()) != 0
}

/// peer_crypto->verify(slot, plain, length, plain + length + 1, signature_n) over the plain buffer.
pub fn crypto_verify(slot: u32, length: usize, signature_n: usize) -> bool {
    let plain = STATE.plain.as_ptr().cast::<c_char>();
    crypto_verify_c(slot, plain, length, plain.wrapping_add(length + 1), signature_n) != 0
}

x4::c_api! {
    module "core/net/peer" prefix x4peer;
    state {
        peer_window: c_int = STATE.window;
        peer_state: c_uint = STATE.links;
        peer_routed: c_uint = STATE.routed;
        peer_pending: c_uint = STATE.pending;
        peer_socket: u64 = STATE.socket;
        peer_relay: SocketAddress = STATE.relay;
        peer_routes: [SocketAddress; 8] = STATE.routes;
        peer_final: u64 = STATE.final_tick;
        peer_last: u64 = STATE.last_tick;
        peer_sent: u64 = STATE.sent;
        peer_received: u64 = STATE.received;
        peer_dropped: u64 = STATE.dropped;
        peer_duplicates: u64 = STATE.duplicates;
        peer_stale: u64 = STATE.stale;
        peer_runs: u64 = STATE.runs;
        peer_first: u64 = STATE.first;
        peer_relay_first: u64 = STATE.relay_first;
        peer_behind_max: u64 = STATE.behind_max;
        peer_unreachable: u64 = STATE.unreachable;
        peer_scratch: [c_char; 2048] = STATE.scratch;
        peer_wc_keys: [Key; 8] = STATE.wc_keys;
        peer_forged: u64 = STATE.forged;
    }
    functions {
        fn peer_on() -> c_int = flag(is_on());
        fn peer_links_configure(m: c_int, started: c_int) -> c_int = flag(set_window(m, started != 0));
        fn peer_config_ok() -> c_int = flag(is_window_ok());
        fn peer_close() = close();
        fn peer_reset() = reset();
        fn peer_entry_at(tick: u64, create: c_int) -> *mut Entry = entry_at_c(tick, create);
        fn peer_parse_address(s: *const c_char, n: usize, out: *mut SocketAddress) -> c_int =
            parse_address_c(s, n, out);
        fn peer_send(to: *const SocketAddress, data: *const c_char, length: usize) = send_c(to, data, length);
        fn peer_datagram(data: *const c_char, n: usize, from: *const SocketAddress) -> c_uint =
            datagram_c(data, n, from);
        fn peer_poll(now: u64) -> c_uint = poll(now);
        fn peer_sealed(tick: u64, blob: *const c_char) -> c_uint = sealed_c(tick, blob);
        fn peer_block(ms: c_uint, reason: *mut c_uint) -> c_int = block_c(ms, reason);
        fn peer_holds(tick: u64) -> c_int = flag(holds(tick));
        fn peer_take(tick: u64) -> c_int = flag(take(tick));
        fn peer_permit(tick: u64, blobs: *mut [c_char; 481]) -> c_int = permit_c(tick, blobs);
        fn peer_resend_from(from: u64) -> u64 = resend_from(from);
        fn peer_status(out: *mut c_char, capacity: usize) -> c_int = status_c(out, capacity);
    }
    imports {
        fn relay_socket() -> usize = "(size_t)connection";
        fn session_token() -> CText = "secret";
        fn own_slot() -> u32 = "stats.slot";
        fn completed_tick() -> u64 = "stats.completed";
        fn wire_version() -> u32 = "wire_version";
        fn clients() -> u32 = "wire_clients";
        fn window_k() -> u32 = "wire_lookahead";
        fn wcg_armed_c() -> c_int = "wcg.armed";
        fn wcg_established_c() -> c_int = "wcg.established";
        fn wcg_keyed_c() -> c_int = "wcg.keyed";
        fn wcg_group_c() -> *const u8 = "wcg.group";
        fn wcg_sid_c() -> *const u8 = "wcg.sid";
        fn wcg_roster_c() -> *const u8 = "&wcg.roster[0][0]";
        fn wcg_sign_sk_c() -> *const u8 = "wcg.hs.sign_sk";
        fn wire_send_c(data: *const c_char, n: usize) -> c_int = "gate_wire_send(data, n)";
        fn decimal_c(s: *const c_char, n: usize, out: &mut u64) -> usize = "lookahead_decimal(s, n, out)";
        fn blob_span_c(s: *const c_char, n: usize) -> c_int = "gate_blob_span(s, n)";
        fn input_copy_c(i: c_uint, blob: *const c_char) = "(void)memcpy(blob_inputs[i], blob, strlen(blob) + 1)";
        fn nat_local_port() -> u32 = "peer_nat->local_port()";
        fn nat_route_c(socket: usize, slot: c_uint, advertised: *const SocketAddress, route: *mut SocketAddress)
            -> c_int = "peer_nat->route((SOCKET)socket, slot, advertised, route)";
        fn nat_datagram_c(socket: usize, from: *const SocketAddress, data: *const c_char, length: usize) -> c_int =
            "peer_nat->datagram((SOCKET)socket, from, data, length)";
        fn nat_is_traversal_c() -> c_int = "peer_nat == &peer_nat_traversal";
        fn nat_name() -> CText = "peer_nat->name";
        fn crypto_name() -> CText = "peer_crypto->name";
        fn crypto_open_c(sealed: *const c_char, length: usize, out: *mut c_char, capacity: usize) -> usize =
            "peer_crypto->open(sealed, length, out, capacity)";
        fn crypto_seal_c(plain: *const c_char, length: usize, out: *mut c_char, capacity: usize) -> usize =
            "peer_crypto->seal(plain, length, out, capacity)";
        fn crypto_sign_c(record: *const c_char, length: usize, signature: *mut c_char, capacity: usize) -> c_int =
            "peer_crypto->sign(record, length, signature, capacity)";
        fn crypto_verify_c(slot: c_uint, record: *const c_char, length: usize, signature: *const c_char,
                           signature_length: usize) -> c_int =
            "peer_crypto->verify(slot, record, length, signature, signature_length)";
        fn traversal_service(now: u64) = "peer_traversal_service(now)";
        fn traversal_alive(slot: c_uint, now: u64) = "nat_core_alive(&peer_traversal, slot, now)";
        fn traversal_reset() =
            "(void)(memset(&peer_traversal, 0, sizeof(peer_traversal)), peer_traversal.closed = 1, peer_traversal_started = 0)";
    }
    constants {
        PEER_VERSION = VERSION;
        PEER_RING = RING;
        PEER_STOP_MISMATCH = STOP_MISMATCH;
        PEER_STOP_EQUIVOCATION = STOP_EQUIVOCATION;
        PEER_DATAGRAM_MAX = DATAGRAM_MAX;
        PEER_SIGNATURE_HEX_MAX = SIGNATURE_HEX_MAX;
        PEER_HELLO_MS = HELLO_MS;
        PEER_OFF = LINKS_OFF;
        PEER_HELLO = LINKS_HELLO;
        PEER_ACTIVE = LINKS_ACTIVE;
        PEER_REFUSED = LINKS_REFUSED;
        PEER_FAILED = LINKS_FAILED;
        LOOKAHEAD_STOP_CONFLICT = STOP_PERMIT_CONFLICT;
    }
    layouts {
        type peer_entry = Entry { tick: tick, used: used, have: have, final: is_final, ran: ran,
                                  complete_us: complete_us, permit_us: permit_us, blobs: blobs };
        type wc_key = Key { base: base, channel: channel, sender: sender, receiver: receiver, generation: generation,
                            epoch_shift: epoch_shift };
        struct sockaddr_in = x4::net::SocketAddress { sin_family: family, sin_port: port, sin_addr: address,
                                                      sin_zero: zero };
    }
    c_includes {
        "core/net/peer/c_stubs.h";
        "core/net/peer/c_traversal.h";
    }
}
