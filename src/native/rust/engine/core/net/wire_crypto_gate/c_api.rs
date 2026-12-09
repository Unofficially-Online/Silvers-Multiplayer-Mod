//! What the C unit sees of the gate's wire crypto while C code still reads it (tools/dev/rust_shell.py): the state
//! record `wcg`, the entry points, and one import per gate global and call it needs (the relay socket, the
//! session token, the stats, the wire settings, the own proposal, the window and the timing helper).
use x4::CText;
use x4::c::{LargeInteger, Word, c_char, c_int, c_uint, flag, slice, slice_mut, void as c_void};

use crate::core::net::wire_crypto::CREDENTIAL_LENGTH;

use super::credential_arm::arm_credential;
use super::datagrams_decode::{accept, receive_datagram};
use super::datagrams_encode::send_datagram;
use super::handshake_resolve::resolve_handshake;
use super::random_read::read_random;
use super::reports_encode::encode_report_signature;
use super::state::STATE;
use super::status_write::write_status;
use super::types::{RING, STOP_HANDSHAKE, STOP_INVALID, Wcg};

/// gate_crypto_random for C (peer.h, the NAT instance): C refuses more than 4 GiB before touching `out`; a NULL
/// `out` with n > 0 ends the process (C's BCryptGenRandom would refuse it; every caller passes an array).
fn random_c(out: *mut c_void, n: usize) -> c_int {
    if u32::try_from(n).is_err() {
        return 0;
    }
    assert!(!out.is_null() || n == 0, "gate_crypto_random: out");
    flag(read_random(slice_mut(out.cast::<u8>(), n)))
}

/// The credential C passes to wcg_configure: None for NULL; a length the credential cannot have is passed empty
/// (C refuses it before reading a byte).
fn credential_of<'a>(credential: *const c_char, n: usize) -> Option<&'a [u8]> {
    if credential.is_null() {
        return None;
    }
    Some(slice(credential.cast::<u8>(), if n == CREDENTIAL_LENGTH { n } else { 0 }))
}

/// gate_wire_send for C: the caller's `n` bytes (every caller passes a buffer).
fn send_c(data: *const c_char, n: usize) -> c_int {
    send_datagram(slice(data.cast::<u8>(), n), n)
}

/// wcg_accept for C: `size` bytes, and the one after them that C writes the 0 to when there is no 0 inside.
fn accept_c(text: *mut c_char, size: usize) -> c_int {
    let has_nul = slice(text.cast::<u8>(), size).contains(&0);
    accept(slice_mut(text.cast::<u8>(), if has_nul { size } else { size + 1 }), size)
}

/// The caller's receive buffer for gate_wire_recv: capacity + 1 bytes (every caller passes sizeof - 1, and C
/// writes the 0 after an opened text of `capacity` bytes); none for a capacity below 0.
fn reply_buffer<'a>(reply: *mut c_char, capacity: c_int) -> &'a mut [u8] {
    slice_mut(reply.cast::<u8>(), usize::try_from(capacity).map_or(0, |capacity| capacity + 1))
}

/// wcg_prepare for C: the caller's `capacity`-byte packet; `length` read before the handshake (C reads it after;
/// the caller's local does not change meanwhile) and written back only when it grew.
fn prepare_c(packet: *mut c_char, length: *mut c_int, capacity: usize) -> c_uint {
    let length = Word::from_c(length).expect("length");
    let before = length.get();
    let mut n = before;
    let reason = encode_report_signature(slice_mut(packet.cast::<u8>(), capacity), &mut n);
    if n != before {
        length.set(n);
    }
    reason
}

/// wcg_status for C: C's snprintf needs a buffer when the capacity is not 0.
fn status_c(out: *mut c_char, capacity: usize) -> c_int {
    assert!(!out.is_null() || capacity == 0, "wcg_status: out");
    let mut row = x4::Row::begin_c(out, capacity);
    write_status(&mut row, capacity)
}

/// The gate's own proposal for the completed tick (blob_proposal, read with strlen).
pub fn own_proposal() -> &'static [u8] {
    x4::c::cstr(blob_proposal_c()).expect("blob_proposal")
}

/// gate_blob_span of a blob's hex text: even length, at most 480 characters, lowercase hex only.
pub fn blob_span(text: &[u8]) -> bool {
    blob_span_c(text.as_ptr().cast(), text.len()) != 0
}

/// ft_us(begin, end): microseconds between two performance counter values (status only).
pub fn elapsed_us(begin: i64, end: i64) -> u64 {
    elapsed_us_c(LargeInteger(begin), LargeInteger(end))
}

/// closed_window(): the game window was closed.
pub fn window_closed() -> bool {
    closed_window_c() != 0
}

x4::c_api! {
    module "core/net/wire_crypto_gate" prefix x4wcg;
    state {
        wcg: Wcg = STATE.wcg;
    }
    functions {
        fn gate_crypto_random(out: *mut c_void, n: usize) -> c_int = random_c(out, n);
        fn wcg_configure(credential: *const c_char, n: usize) -> c_int =
            flag(arm_credential(credential_of(credential, n)));
        fn gate_wire_send(data: *const c_char, n: usize) -> c_int = send_c(data, n);
        fn gate_wire_sealed() -> c_int = STATE.wcg.armed.get();
        fn wcg_accept(text: *mut c_char, size: usize) -> c_int = accept_c(text, size);
        fn gate_wire_recv(reply: *mut c_char, capacity: c_int) -> c_int =
            receive_datagram(reply_buffer(reply, capacity), capacity);
        fn wcg_establish() -> c_uint = resolve_handshake();
        fn wcg_prepare(packet: *mut c_char, length: *mut c_int, capacity: usize) -> c_uint =
            prepare_c(packet, length, capacity);
        fn wcg_status(out: *mut c_char, capacity: usize) -> c_int = status_c(out, capacity);
    }
    imports {
        fn relay_socket() -> usize = "(size_t)connection";
        fn session_token() -> CText = "secret";
        fn own_slot() -> u32 = "stats.slot";
        fn completed_tick() -> u64 = "stats.completed";
        fn wire_version() -> u32 = "wire_version";
        fn clients() -> u32 = "wire_clients";
        fn window_k() -> u32 = "wire_lookahead";
        fn gate_started() -> c_int = "used";
        fn session_timeout_ms() -> u32 = "timeout_ms";
        fn blob_proposal_c() -> *const c_char = "blob_proposal";
        fn blob_span_c(s: *const c_char, n: usize) -> c_int = "gate_blob_span(s, n)";
        fn closed_window_c() -> c_int = "closed_window()";
        fn elapsed_us_c(begin: LargeInteger, end: LargeInteger) -> u64 = "ft_us(begin, end)";
    }
    constants {
        WCG_STOP_INVALID = STOP_INVALID;
        WCG_STOP_HANDSHAKE = STOP_HANDSHAKE;
        WCG_RING = RING;
    }
    layouts {
        type wcg_state = Wcg { armed: armed, established: established, keyed: keyed, stop: stop, sid: sid,
                               relay_pk: relay_pk, psk: psk, credential: credential, group: group, roster: roster,
                               fingerprint: fingerprint, hs: hs, tx: tx, rx: rx, verified_tick: verified_tick,
                               verified_used: verified_used, verified_hash: verified_hash, hellos: hellos,
                               keyreqs: keyreqs, reports: reports, permits: permits, cached: cached,
                               records: records, dropped: dropped, sign_us: sign_us, verify_us: verify_us,
                               establish_ms: establish_ms };
    }
}
