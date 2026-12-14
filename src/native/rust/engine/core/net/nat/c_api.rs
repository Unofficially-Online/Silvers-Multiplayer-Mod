//! What the C unit sees of the NAT core while it is Rust (tools/dev/rust_shell.py): every nat_* function peer.h,
//! nat_net.h, nat_portmap.h and the tests call, on the caller's records, and the send callback. Kept C (nat/c_kept.h): nat_msg_addf (variadic), nat_wanted, nat_core_reason and nat_core_describe.
use core::ffi::c_void;

use x4::CText;
use x4::c::*;

use super::candidates_resolve::{ip_loopback, ip_private, ip_unusable, pair_unpunchable};
use super::cores_set::{close, init, set_alive, set_defaults, set_mapped};
use super::datagrams_read::read_datagram;
use super::macs_compute::hmac;
use super::macs_verify::verify;
use super::paths_find::{find_path, find_peer};
use super::texts_decode::{Fields, decode_addr, decode_hex, decode_uint, split};
use super::texts_encode::{encode_hex, format_addr, msg_seal, msg_start};
use super::timers_resolve::poll;
use super::types::{
    Addr, CANDIDATES_MAX, Candidate, Config, Core, DATAGRAM_MAX, FIELDS_MAX, Msg, NONCES, PEERS_MAX, Peer,
    REQUEST_MIN, SEEN, VALID,
};

/// The caller's send callback (C's nat_send_fn).
pub type SendFn = Option<extern "C" fn(Opaque, Addr, *const c_char, usize)>;

/// Where the core sends: the caller's callback and its context.
pub struct Sender {
    /// The callback (C calls it without a NULL check).
    send: SendFn,
    /// Its context, passed through.
    context: Opaque,
}

impl Sender {
    /// Sends `data` to `to` through the caller's callback.
    pub fn to(&self, to: Addr, data: &[u8]) {
        let send = self.send.expect("nat send callback");
        send(self.context, to, data.as_ptr().cast(), data.len());
    }
}

/// C's nat_fields: the copy, a pointer to each field in it, the count.
#[repr(C)]
pub struct FieldsC {
    /// The copy with each '|' made 0.
    pub buffer: [c_char; DATAGRAM_MAX + 1],
    /// Each field's start in `buffer`.
    pub f: [*mut c_char; FIELDS_MAX as usize],
    /// Fields found.
    pub n: c_uint,
}

/// The caller's core record (C faults on NULL).
fn core_mut<'a>(n: *mut Core) -> &'a mut Core {
    assert!(!n.is_null(), "nat core");
    &mut slice_mut(n, 1)[0]
}

/// A NUL-terminated text C reads with strlen (NULL faults as C's first read).
fn text<'a>(t: *const c_char) -> &'a [u8] {
    cstr(t).expect("nat text")
}

/// A (pointer, length) datagram (NULL only with length 0).
fn bytes<'a>(data: *const c_char, length: usize) -> &'a [u8] {
    assert!(!data.is_null() || length == 0, "nat data");
    slice(data.cast::<u8>(), length)
}

/// nat_hmac for C: `out` gets 32 bytes.
fn hmac_c(key: *const u8, key_length: usize, data: *const c_void, length: usize, out: *mut u8) {
    let mac = hmac(slice(key, key_length), slice(data.cast::<u8>(), length));
    slice_mut(out, 32).copy_from_slice(&mac);
}

/// nat_unhex for C: `out` gets `length` bytes when the text is 2 * length lowercase hex.
fn unhex_c(t: *const c_char, out: *mut u8, length: usize) -> c_int {
    let t = text(t);
    if t.len() != 2 * length {
        return 0;
    }
    flag(decode_hex(t, slice_mut(out, length)))
}

/// nat_uint for C: `out` written only on success.
fn uint_c(t: *const c_char, max: u64, out: *mut u64) -> c_int {
    match decode_uint(text(t), max) {
        Some(v) => {
            Word::from_c(out).expect("out").set(v);
            1
        }
        None => 0,
    }
}

/// nat_addr_parse for C: `out` written only on success.
fn addr_parse_c(t: *const c_char, out: *mut Addr) -> c_int {
    match decode_addr(text(t)) {
        Some(a) => {
            slice_mut(out, 1)[0] = a;
            1
        }
        None => 0,
    }
}

/// nat_addr_format for C: snprintf's count; a NULL buffer only with capacity 0.
fn addr_format_c(a: Addr, out: *mut c_char, capacity: usize) -> c_int {
    assert!(!out.is_null() || capacity == 0, "nat_addr_format: out");
    format_addr(a, slice_mut(out.cast::<u8>(), capacity))
}

/// nat_split for C: the fields as pointers into the caller's record.
fn split_c(data: *const c_char, length: usize, out: *mut FieldsC) -> c_int {
    let record = &mut slice_mut(out, 1)[0];
    if !(6..=DATAGRAM_MAX).contains(&length) || bytes(data, 6) != b"NGNAT|" {
        return 0;
    }
    let mut fields = Fields::EMPTY;
    let ok = split(bytes(data, length), &mut fields);
    for (to, &from) in record.buffer.iter_mut().zip(&fields.buffer[..=length]) {
        *to = from as c_char;
    }
    if fields.n == 0 && !ok {
        return 0; // refused before the split (a 0 inside): C left n and f as they were
    }
    record.n = fields.n;
    let base = record.buffer.as_mut_ptr();
    for i in 0..fields.n as usize {
        record.f[i] = base.wrapping_add(fields.starts[i]);
    }
    flag(ok)
}

/// nat_core_init for C: the record zeroed as C's memset, then checked; NULL or the refusal text.
fn core_init_c(n: *mut Core, c: *const Config) -> CText {
    slice_mut(n.cast::<u8>(), core::mem::size_of::<Core>()).fill(0);
    let config = *refer(c).expect("nat config");
    init(core_mut(n), &config).unwrap_or(CText::NULL)
}

/// nat_config_defaults for C: the record zeroed as C's memset, then the defaults.
fn config_defaults_c(c: *mut Config) {
    slice_mut(c.cast::<u8>(), core::mem::size_of::<Config>()).fill(0);
    set_defaults(&mut slice_mut(c, 1)[0]);
}

/// nat_core_path for C: path and rtt written only for DIRECT, each only when given.
fn core_path_c(n: *const Core, k: c_uint, path: *mut Addr, rtt_ms: *mut u32) -> c_int {
    let (answer, direct) = find_path(refer(n).expect("nat core"), k);
    if let Some((to, rtt)) = direct {
        if !path.is_null() {
            slice_mut(path, 1)[0] = to;
        }
        if let Some(word) = Word::from_c(rtt_ms) {
            word.set(rtt);
        }
    }
    answer
}

/// nat_msg_start for C.
fn msg_start_c(m: *mut Msg, kind: *const c_char) {
    msg_start(&mut slice_mut(m, 1)[0], text(kind));
}

/// nat_msg_seal for C.
fn msg_seal_c(m: *mut Msg, key: *const u8, key_length: usize, pad_to: usize) -> c_int {
    flag(msg_seal(&mut slice_mut(m, 1)[0], slice(key, key_length), pad_to))
}

x4::c_api! {
    module "core/net/nat" prefix x4nat;
    functions {
        fn nat_hmac(key: *const u8, key_length: usize, data: *const c_void, length: usize, out: *mut u8) =
            hmac_c(key, key_length, data, length, out);
        fn nat_hex(bytes: *const u8, length: usize, out: *mut c_char) =
            encode_hex(slice(bytes, length), slice_mut(out, 2 * length + 1));
        fn nat_unhex(text: *const c_char, out: *mut u8, length: usize) -> c_int = unhex_c(text, out, length);
        fn nat_uint(text: *const c_char, max: u64, out: *mut u64) -> c_int = uint_c(text, max, out);
        fn nat_addr_format(a: Addr, out: *mut c_char, capacity: usize) -> c_int = addr_format_c(a, out, capacity);
        fn nat_addr_parse(text: *const c_char, out: *mut Addr) -> c_int = addr_parse_c(text, out);
        fn nat_ip_private(ip: u32) -> c_int = flag(ip_private(ip));
        fn nat_ip_loopback(ip: u32) -> c_int = flag(ip_loopback(ip));
        fn nat_ip_unusable(ip: u32) -> c_int = flag(ip_unusable(ip));
        fn nat_msg_start(m: *mut Msg, kind: *const c_char) = msg_start_c(m, kind);
        fn nat_msg_seal(m: *mut Msg, key: *const u8, key_length: usize, pad_to: usize) -> c_int =
            msg_seal_c(m, key, key_length, pad_to);
        fn nat_split(data: *const c_char, length: usize, out: *mut FieldsC) -> c_int = split_c(data, length, out);
        fn nat_verify(data: *const c_char, length: usize, key: *const u8, key_length: usize) -> c_int =
            flag(verify(bytes(data, length), slice(key, key_length)));
        fn nat_config_defaults(c: *mut Config) = config_defaults_c(c);
        fn nat_core_init(n: *mut Core, c: *const Config) -> CText = core_init_c(n, c);
        fn nat_core_input(n: *mut Core, now: u64, from: Addr, data: *const c_char, length: usize, send: Option<extern "C" fn(Opaque, Addr, *const c_char, usize)>,
                          context: Opaque) -> c_int =
            flag(read_datagram(core_mut(n), now, from, bytes(data, length), &Sender { send, context }));
        fn nat_core_poll(n: *mut Core, now: u64, send: Option<extern "C" fn(Opaque, Addr, *const c_char, usize)>, context: Opaque) -> u64 =
            poll(core_mut(n), now, &Sender { send, context });
        fn nat_core_path(n: *const Core, k: c_uint, path: *mut Addr, rtt_ms: *mut u32) -> c_int =
            core_path_c(n, k, path, rtt_ms);
        fn nat_core_peer_of(n: *const Core, from: Addr) -> c_uint = find_peer(refer(n).expect("nat core"), from);
        fn nat_core_alive(n: *mut Core, k: c_uint, now: u64) = set_alive(core_mut(n), k, now);
        fn nat_core_set_mapped(n: *mut Core, mapped: Addr, now: u64) = set_mapped(core_mut(n), mapped, now);
        fn nat_core_close(n: *mut Core, send: Option<extern "C" fn(Opaque, Addr, *const c_char, usize)>, context: Opaque) = close(core_mut(n), &Sender { send, context });
        fn nat_pair_unpunchable(my_map: c_uint, my_filter: c_uint, peer_map: c_uint, peer_filter: c_uint) -> c_int =
            flag(pair_unpunchable(my_map, my_filter, peer_map, peer_filter));
    }
    constants {
        NAT_PEERS_MAX = PEERS_MAX;
        NAT_CANDIDATES_MAX = CANDIDATES_MAX;
        NAT_REQUEST_MIN = REQUEST_MIN;
        NAT_DATAGRAM_MAX = DATAGRAM_MAX;
        NAT_FIELDS_MAX = FIELDS_MAX;
        NAT_NONCES = NONCES;
        NAT_SEEN = SEEN;
        NAT_VALID = VALID;
    }
    layouts {
        type nat_addr = Addr { ip: ip, port: port };
        type nat_config = Config { slot: slot, clients: clients, token: token, instance: instance, server: server,
                                   lan: lan, mapped: mapped, want: want, share_lan: share_lan,
                                   allow_loopback: allow_loopback, hello_ms: hello_ms, classify_ms: classify_ms,
                                   ask_ms: ask_ms, ask_timeout_ms: ask_timeout_ms, probe_ms: probe_ms,
                                   punch_ms: punch_ms, upgrade_ms: upgrade_ms, keepalive_ms: keepalive_ms,
                                   keepalive_fast_ms: keepalive_fast_ms, dead_ms: dead_ms, retry_ms: retry_ms,
                                   refresh_ms: refresh_ms, attempts_max: attempts_max };
        type nat_candidate = Candidate { addr: addr, kind: kind, confirmed: confirmed };
        type nat_peer = Peer { state: state, attempts: attempts, mapping: mapping, filter: filter, ncand: ncand,
                               nvalid: nvalid, decided: decided, keyed: keyed, selected: selected,
                               ask_since: ask_since, next_ask: next_ask, punch_until: punch_until,
                               next_probe: next_probe, upgrade_until: upgrade_until, last_heard: last_heard,
                               next_keepalive: next_keepalive, retry_at: retry_at, direct_since: direct_since,
                               instance: instance, key: key, cand: cand, path: path, valid: valid, out: out,
                               seen: seen, out_next: out_next, seen_next: seen_next, nvalid_next: nvalid_next,
                               rtt_ms: rtt_ms, probes_sent: probes_sent, acks_received: acks_received,
                               paths_lost: paths_lost, reason: reason };
        type nat_core = Core { cfg: cfg, instance_hex: instance_hex, rkey: rkey, seq: seq,
                               nonce_counter: nonce_counter, start_ms: start_ms, next_hello: next_hello,
                               classify_until: classify_until, final_hello_seq: final_hello_seq, seen: seen,
                               seen_ok: seen_ok, ftest_ok: ftest_ok, alt_contacted: alt_contacted,
                               classified: classified, registered: registered, closed: closed, started: started,
                               mapping: mapping, filter: filter, peer: peer };
        type nat_msg = Msg { data: data, length: length, bad: bad };
        type nat_fields = FieldsC { buffer: buffer, f: f, n: n };
    }
    c_includes {
        "core/net/nat/c_format.h";
        "core/net/nat/c_kept.h";
    }
}
