//! What the C unit sees of the wire crypto while C code still reads it (tools/dev/rust_shell.py).
use core::ffi::c_void;

use x4::c::*;
use x4::crypto::crypto_blake2b_ctx;

use super::types::{self, Client, KEY_BYTES, Key, PLAIN_MAX, Rx, SID_BYTES, SIG_BYTES, Tx};
use super::*;

/// A fixed-size array C passes by pointer; None for NULL.
fn array<'a, const N: usize>(at: *const u8) -> Option<&'a [u8; N]> {
    (!at.is_null()).then(|| slice(at, N).try_into().expect("array"))
}

/// A fixed-size array C writes through a pointer; None for NULL.
fn array_mut<'a, const N: usize>(at: *mut u8) -> Option<&'a mut [u8; N]> {
    (!at.is_null()).then(|| slice_mut(at, N).try_into().expect("array"))
}

/// A fixed-size array C reads or writes unchecked (NULL ends the process, as C's fault would).
fn need<'a, const N: usize>(at: *mut u8, name: &str) -> &'a mut [u8; N] {
    array_mut(at).expect(name)
}

/// A fixed-size array C reads unchecked (NULL ends the process, as C's fault would).
fn need_ref<'a, const N: usize>(at: *const u8, name: &str) -> &'a [u8; N] {
    array(at).expect(name)
}

/// `n` bytes C passes by pointer; None for NULL.
fn bytes<'a>(at: *const u8, n: usize) -> Option<&'a [u8]> {
    (!at.is_null()).then(|| slice(at, n))
}

/// `n` bytes C reads unchecked: NULL with n > 0 ends the process (C's fault), NULL with 0 is empty.
fn need_bytes<'a>(at: *const u8, n: usize, name: &str) -> &'a [u8] {
    if n > 0 { bytes(at, n).expect(name) } else { &[] }
}

/// A C record or word written through a pointer; None for NULL.
fn out<'a, T>(at: *mut T) -> Option<&'a mut T> {
    slice_mut(at, 1).first_mut()
}

/// `n` bytes C passes with a length that must be exactly `want`: None for NULL, empty when the length differs (the
/// module refuses it before reading a byte, as C does).
fn exact<'a>(at: *const u8, n: usize, want: usize) -> Option<&'a [u8]> {
    bytes(at, if n == want { n } else { 0 })
}

/// C's out-parameters of wc_peer_open, as C passes them.
struct PeerOutsArrays {
    /// `unsigned *slot`.
    slot: *mut c_uint,
    /// `uint64_t *tick`.
    tick: *mut u64,
    /// `uint8_t blob[WC_BLOB_MAX]`.
    blob: *mut u8,
    /// `size_t *blob_n`.
    blob_n: *mut usize,
    /// `uint8_t sig[WC_SIG]`.
    sig: *mut u8,
}

/// A hex text C reads pair by pair: at most 2n bytes, ending at its 0; none read when n is 0 (C reads no pair).
fn hex<'a>(at: *const c_char, n: usize) -> &'a [u8] {
    if n == 0 { &[] } else { cstr_bounded(at, 2 * n).expect("hex") }
}

/// wc_open_key over C's pointers.
#[allow(clippy::too_many_arguments)]
fn open_key(
    k: *const Key,
    sid: *const u8,
    input: *const u8,
    n: usize,
    plain: *mut u8,
    capacity: usize,
    plain_n: *mut usize,
    counter: *mut u64,
) -> c_int {
    let plain = (!plain.is_null()).then(|| slice_mut(plain, capacity.min(PLAIN_MAX)));
    flag(decode_with_key(refer(k), array(sid), bytes(input, n), plain, out(plain_n), out(counter)))
}

/// wc_peer_open over C's pointers: `keys` and `roster` hold `clients` entries (the buffer contract of peer.h).
#[allow(clippy::too_many_arguments)]
fn peer_open(
    keys: *const Key,
    roster: *const [u8; KEY_BYTES],
    sid: *const u8,
    clients: u32,
    lookahead: u32,
    input: *const u8,
    n: usize,
    outs: PeerOutsArrays,
) -> c_int {
    let count = clients.min(types::SLOTS_MAX) as usize;
    let keys = (!keys.is_null()).then(|| refer_slice(keys, count));
    let roster = (!roster.is_null()).then(|| refer_slice(roster, count));
    let outs = PeerOuts {
        slot: out(outs.slot),
        tick: out(outs.tick),
        blob: array_mut(outs.blob),
        blob_n: out(outs.blob_n),
        sig: array_mut(outs.sig),
    };
    decode_peer_datagram(
        keys.map(|keys| move |s: usize| &keys[s - 1]),
        roster.map(|roster| move |s: usize| &roster[s - 1]),
        array(sid),
        clients,
        lookahead,
        bytes(input, n),
        outs,
    )
}

x4::c_api! {
    module "core/net/wire_crypto" prefix x4wc;
    functions {
        fn wc_le64(p: *mut u8, v: u64) = write_le64(need::<8>(p, "p"), v);
        fn wc_get64(p: *const u8) -> u64 = read_le64(need_ref::<8>(p, "p"));
        fn wc_domain(out: *mut u8, name: *const c_char) = write_domain(need::<16>(out, "out"), cstr(name).expect("name"));
        fn wc_zero(p: *const u8, n: usize) -> c_int = flag(is_zero(need_bytes(p, n, "p")));
        fn wc_hex_value(c: c_char) -> c_int = hex_value(c as u8);
        fn wc_unhex(out: *mut u8, hex_text: *const c_char, n: usize) -> c_int =
            flag(unhex(slice_mut(out, n), hex(hex_text, n), n));
        fn wc_key_init(k: *mut Key, base: *const u8, channel: c_uint, sender: c_uint, receiver: c_uint,
                       generation: c_uint) =
            *out(k).expect("k") = compute_key(need_ref(base, "base"), channel, sender, receiver, generation);
        fn wc_tx_init(t: *mut Tx, base: *const u8, channel: c_uint, sender: c_uint, receiver: c_uint,
                      generation: c_uint) =
            compute_tx(out(t).expect("t"), need_ref(base, "base"), channel, sender, receiver, generation);
        fn wc_rx_init(r: *mut Rx, base: *const u8, channel: c_uint, sender: c_uint, receiver: c_uint,
                      generation: c_uint) =
            compute_rx(out(r).expect("r"), need_ref(base, "base"), channel, sender, receiver, generation);
        fn wc_subkey(k: *const Key, epoch: u64, key_out: *mut u8) =
            compute_subkey(refer(k).expect("k"), epoch, need(key_out, "out"));
        fn wc_header(h: *mut u8, k: *const Key, counter: u64) =
            write_header(need::<16>(h, "h"), refer(k).expect("k"), counter);
        fn wc_header_matches(input: *const u8, n: usize, k: *const Key) -> c_int = {
            // C's order: the length, the magic, then k's fields.
            let header = || need_bytes(input, types::OVERHEAD_BYTES, "in");
            flag(n >= types::OVERHEAD_BYTES && &header()[..4] == b"X4C1" && is_header_of(header(), refer(k).expect("k")))
        };
        fn wc_seal(t: *mut Tx, sid: *const u8, plain: *const c_void, n: usize, output: *mut u8, capacity: usize)
            -> usize = encode_seal(out(t), array(sid), bytes(plain.cast(), n.min(PLAIN_MAX)), n,
                                   (!output.is_null()).then(|| slice_mut(output, capacity.min(PLAIN_MAX + 32))));
        fn wc_open_key(k: *const Key, sid: *const u8, input: *const u8, n: usize, plain: *mut u8, capacity: usize,
                       plain_n: *mut usize, counter: *mut u64) -> c_int =
            open_key(k, sid, input, n, plain, capacity, plain_n, counter);
        fn wc_window_fresh(r: *const Rx, c: u64) -> c_int = flag(is_fresh(refer(r).expect("r"), c));
        fn wc_window_mark(r: *mut Rx, c: u64) = write_mark(out(r).expect("r"), c);
        fn wc_open(r: *mut Rx, sid: *const u8, input: *const u8, n: usize, plain: *mut u8, capacity: usize,
                   plain_n: *mut usize) -> c_int =
            decode_datagram(out(r), array(sid), bytes(input, n),
                            (!plain.is_null()).then(|| slice_mut(plain, capacity.min(PLAIN_MAX))), out(plain_n))
            .code();
        fn wc_record(output: *mut u8, sid: *const u8, slot: c_uint, clients: c_uint, lookahead: c_uint, tick: u64,
                     blob: *const u8, n: usize) -> usize =
            encode_record(array_mut(output), array(sid), slot, clients, lookahead, tick,
                          bytes(blob, n.min(types::BLOB_MAX)), n);
        fn wc_record_sign(sig: *mut u8, secret_key: *const u8, sid: *const u8, slot: c_uint, clients: c_uint,
                          lookahead: c_uint, tick: u64, blob: *const u8, n: usize) -> c_int =
            flag(encode_record_signature(array_mut(sig), array(secret_key), array(sid), slot, clients, lookahead,
                                         tick, bytes(blob, n.min(types::BLOB_MAX)), n));
        fn wc_record_verify(sig: *const u8, public_key: *const u8, sid: *const u8, slot: c_uint, clients: c_uint,
                            lookahead: c_uint, tick: u64, blob: *const u8, n: usize) -> c_int =
            flag(verify_record(array(sig), array(public_key), array(sid), slot, clients, lookahead, tick,
                               bytes(blob, n.min(types::BLOB_MAX)), n));
        fn wc_permit_source(tick: u64, lookahead: c_uint) -> u64 = compute_permit_source(tick, lookahead);
        fn wc_records_begin(h: *mut crypto_blake2b_ctx) = encode_records_begin(out(h).expect("h"));
        fn wc_records_slot(h: *mut crypto_blake2b_ctx, blob: *const u8, n: usize, sig: *const u8) =
            encode_records_slot(out(h).expect("h"), need_bytes(blob, n, "blob"), need_ref(sig, "sig"));
        fn wc_records_end(h: *mut crypto_blake2b_ctx, output: *mut u8) =
            encode_records_end(out(h).expect("h"), need(output, "out"));
        fn wc_permit_message(m: *mut u8, sid: *const u8, tick: u64, clients: c_uint, lookahead: c_uint,
                             records: *const u8) -> c_int =
            flag(encode_permit_message(array_mut(m), array(sid), tick, clients, lookahead, array(records)));
        fn wc_permit_sign(sig: *mut u8, relay_secret: *const u8, sid: *const u8, tick: u64, clients: c_uint,
                          lookahead: c_uint, records: *const u8) -> c_int =
            flag(encode_permit_signature(array_mut(sig), array(relay_secret), array(sid), tick, clients, lookahead,
                                         array(records)));
        fn wc_permit_verify(sig: *const u8, relay_public: *const u8, sid: *const u8, tick: u64, clients: c_uint,
                            lookahead: c_uint, records: *const u8) -> c_int =
            flag(verify_permit(array(sig), array(relay_public), array(sid), tick, clients, lookahead, array(records)));
        fn wc_slot_psk(psk: *mut u8, master: *const u8, sid: *const u8, slot: c_uint) =
            compute_slot_psk(need(psk, "psk"), need_ref(master, "master"), need_ref(sid, "sid"), slot);
        fn wc_hello_mac(mac: *mut u8, psk: *const u8, sid: *const u8, hello: *const u8) =
            compute_hello_mac(need(mac, "mac"), need_ref(psk, "psk"), need_ref(sid, "sid"),
                              need_ref::<{ types::HELLO_BYTES }>(hello, "hello"));
        fn wc_welcome_message(m: *mut u8, sid: *const u8, hello: *const u8, welcome: *const u8) =
            encode_welcome_message(need(m, "m"), need_ref(sid, "sid"), need_ref(hello, "hello"),
                                   need_ref::<{ types::WELCOME_BYTES }>(welcome, "welcome"));
        fn wc_session_keys(c2r: *mut u8, r2c: *mut u8, psk: *const u8, sid: *const u8, hello: *const u8,
                           welcome: *const u8, shared: *const u8) =
            compute_session_keys(need(c2r, "c2r"), need(r2c, "r2c"), need_ref(psk, "psk"), need_ref(sid, "sid"),
                                 need_ref(hello, "hello"), need_ref(welcome, "welcome"), need_ref(shared, "shared"));
        fn wc_client_hello(c: *mut Client, sid: *const u8, psk: *const u8, relay_pk: *const u8, slot: c_uint,
                           clients: c_uint, lookahead: c_uint, x_seed: *mut u8, sign_seed: *mut u8,
                           hello: *mut u8) -> c_int =
            flag(encode_hello(out(c), array(sid), array(psk), array(relay_pk), slot, clients, lookahead,
                              array_mut(x_seed), array_mut(sign_seed), array_mut(hello)));
        fn wc_relay_welcome(sid: *const u8, master: *const u8, relay_secret: *const u8, clients: c_uint,
                            lookahead: c_uint, hello: *const u8, n: usize, x_seed: *mut u8, welcome: *mut u8,
                            slot: *mut c_uint, player_pk: *mut u8, from_player: *mut Rx, to_player: *mut Tx)
            -> c_int =
            flag(encode_welcome(array(sid), array(master), array(relay_secret), clients, lookahead,
                                exact(hello, n, types::HELLO_BYTES),
                                array_mut(x_seed), array_mut(welcome), out(slot), array_mut(player_pk),
                                out(from_player), out(to_player)));
        fn wc_client_welcome(c: *mut Client, welcome: *const u8, n: usize, to_relay: *mut Tx, from_relay: *mut Rx)
            -> c_int =
            flag(decode_welcome(out(c), exact(welcome, n, types::WELCOME_BYTES), out(to_relay), out(from_relay)));
        fn wc_roster_check(trailer: *const u8, n: usize, clients: c_uint, slot: c_uint, own_pk: *const u8)
            -> c_int = {
            let expected = KEY_BYTES * (1 + clients.min(types::SLOTS_MAX) as usize);
            flag(verify_roster(exact(trailer, n, expected), clients, slot, array(own_pk)))
        };
        fn wc_peer_key(k: *mut Key, group: *const u8, sid: *const u8, generation: c_uint, sender: c_uint) = {
            let key = compute_peer_key(need_ref(group, "group"), need_ref::<{ SID_BYTES }>(sid, "sid"),
                                       generation, sender);
            *out(k).expect("k") = key;
        };
        fn wc_peer_seal(t: *mut Tx, sid: *const u8, secret_key: *const u8, clients: c_uint, lookahead: c_uint,
                        tick: u64, blob: *const u8, n: usize, output: *mut u8, capacity: usize) -> usize =
            encode_peer_datagram(out(t), array(sid), array(secret_key), clients, lookahead, tick,
                                 bytes(blob, n.min(types::BLOB_MAX)), n,
                                 (!output.is_null()).then(|| slice_mut(output, capacity.min(types::PEER_MAX))));
        fn wc_peer_open(keys: *const Key, roster: *const [u8; 32], sid: *const u8, clients: c_uint,
                        lookahead: c_uint, input: *const u8, n: usize, slot: *mut c_uint, tick: *mut u64,
                        blob: *mut u8, blob_n: *mut usize, sig: *mut u8) -> c_int =
            peer_open(keys, roster, sid, clients, lookahead, input, n,
                      PeerOutsArrays { slot, tick, blob, blob_n, sig });
        fn wc_credential_parse(s: *const c_char, n: usize, relay_pk: *mut u8, psk: *mut u8) -> c_int =
            flag(decode_credential(
                exact(s.cast::<u8>(), n, types::CREDENTIAL_LENGTH),
                array_mut(relay_pk), array_mut(psk)));
        fn wc_kat_equal(got: *const u8, hex_text: *const c_char, n: usize) -> c_int = {
            // C's order: the size, the hex, then `got` (read only when the hex is good).
            let mut want = [0u8; 128];
            flag(n <= want.len() && unhex(&mut want, hex(hex_text, n), n) && need_bytes(got, n, "got") == &want[..n])
        };
        fn wc_selftest() -> c_int = verify_selftest();
    }
    constants {
        WC_KEY = types::KEY_BYTES;
        WC_SID = types::SID_BYTES;
        WC_SIG = SIG_BYTES;
        WC_HEADER = types::HEADER_BYTES;
        WC_TAG = types::TAG_BYTES;
        WC_OVERHEAD = types::OVERHEAD_BYTES;
        WC_PLAIN_MAX = PLAIN_MAX;
        WC_SLOTS_MAX = types::SLOTS_MAX;
        WC_LOOKAHEAD_MAX = types::LOOKAHEAD_MAX;
        WC_BLOB_MAX = types::BLOB_MAX;
        WC_WINDOW = types::WINDOW;
        WC_EPOCH_SHIFT = types::EPOCH_SHIFT;
        WC_HELLO = types::HELLO_BYTES;
        WC_WELCOME = types::WELCOME_BYTES;
        WC_RECORD_HEAD = types::RECORD_HEAD;
        WC_RECORD_MAX = types::RECORD_MAX;
        WC_PERMIT_MESSAGE = types::PERMIT_MESSAGE_BYTES;
        WC_PEER_HEAD = types::PEER_HEAD;
        WC_PEER_MAX = types::PEER_MAX;
        WC_NO_SOURCE = types::NO_SOURCE;
        WC_RELAY = types::RELAY;
        WC_EVERYONE = types::EVERYONE;
        WC_CREDENTIAL_LENGTH = types::CREDENTIAL_LENGTH;
        WC_C2R = types::CHANNEL_C2R;
        WC_R2C = types::CHANNEL_R2C;
        WC_PEER = types::CHANNEL_PEER;
    }
    layouts {
        type wc_key = Key { base: base, channel: channel, sender: sender, receiver: receiver, generation: generation,
                            epoch_shift: epoch_shift };
        type wc_tx = Tx { k: k, next: next };
        type wc_rx = Rx { k: k, top: top, any: any, bits: bits, opened: opened, forged: forged, replayed: replayed };
        type wc_client = Client { sid: sid, psk: psk, relay_pk: relay_pk, x_secret: x_secret, sign_sk: sign_sk,
                                  sign_pk: sign_pk, hello: hello, slot: slot, clients: clients, lookahead: lookahead,
                                  state: state };
        type crypto_blake2b_ctx = crypto_blake2b_ctx { hash: hash, input_offset: input_offset, input: input,
                                                       input_idx: input_idx, hash_size: hash_size };
    }
}
