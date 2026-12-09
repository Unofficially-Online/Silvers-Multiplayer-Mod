//! Peer link datagrams opened: the sender's key from the header's sender byte, then the record's fields and its
//! signature against the roster. Replays are the caller's (no window here).
use super::bytes_decode::read_le64;
use super::datagrams_decode::decode_with_key;
use super::records_verify::verify_record;
use super::types::{BLOB_MAX, KEY_BYTES, Key, OVERHEAD_BYTES, PEER_HEAD, SID_BYTES, SIG_BYTES, SLOTS_MAX};

/// What `decode_peer_datagram` hands out on success (C's out-parameters, each written only when given).
pub struct PeerOuts<'a> {
    /// The sender's slot.
    pub slot: Option<&'a mut u32>,
    /// The record's tick.
    pub tick: Option<&'a mut u64>,
    /// The blob (its first `length` bytes are written).
    pub blob: Option<&'a mut [u8; BLOB_MAX]>,
    /// The blob's length.
    pub blob_n: Option<&'a mut usize>,
    /// The record's signature.
    pub sig: Option<&'a mut [u8; SIG_BYTES]>,
}

/// Opens one peer datagram (C's wc_peer_open; None = NULL; `keys(s)`, `roster(s)`: sender s's key and public key):
/// 1 an authentic record; 0 not authentic for any sender; -2 authentic but its fields or signature are wrong.
#[allow(clippy::too_many_arguments)]
pub fn decode_peer_datagram<'k>(
    keys: Option<impl Fn(usize) -> &'k Key>,
    roster: Option<impl Fn(usize) -> &'k [u8; KEY_BYTES]>,
    sid: Option<&[u8; SID_BYTES]>,
    clients: u32,
    lookahead: u32,
    input: Option<&[u8]>,
    outs: PeerOuts<'_>,
) -> i32 {
    let mut p = [0u8; PEER_HEAD + BLOB_MAX + SIG_BYTES];
    let mut size = 0usize;
    let (Some(keys), Some(roster), Some(input)) = (keys, roster, input) else {
        return 0;
    };
    if input.len() < OVERHEAD_BYTES
        || !(2..=SLOTS_MAX).contains(&clients)
        || !(1..=clients).contains(&u32::from(input[5]))
    {
        return 0;
    }
    let s = usize::from(input[5]);
    if !decode_with_key(Some(keys(s)), sid, Some(input), Some(&mut p[..]), Some(&mut size), None) {
        return 0;
    }
    if size < PEER_HEAD + SIG_BYTES {
        return -2;
    }
    let length = usize::from(p[12]) | usize::from(p[13]) << 8;
    if usize::from(p[0]) != s
        || u32::from(p[1]) != clients
        || u32::from(p[2]) != lookahead
        || p[3] != 0
        || length > BLOB_MAX
        || size != PEER_HEAD + length + SIG_BYTES
    {
        return -2;
    }
    let t = read_le64(&p[4..]);
    let sig: &[u8; SIG_BYTES] =
        p[PEER_HEAD + length..PEER_HEAD + length + SIG_BYTES].try_into().expect("sig");
    if !verify_record(
        Some(sig),
        Some(roster(s)),
        sid,
        s as u32,
        clients,
        lookahead,
        t,
        Some(&p[PEER_HEAD..PEER_HEAD + length]),
        length,
    ) {
        return -2;
    }
    if let Some(slot) = outs.slot {
        *slot = s as u32;
    }
    if let Some(tick) = outs.tick {
        *tick = t;
    }
    if let Some(blob) = outs.blob {
        blob[..length].copy_from_slice(&p[PEER_HEAD..PEER_HEAD + length]);
    }
    if let Some(blob_n) = outs.blob_n {
        *blob_n = length;
    }
    if let Some(out_sig) = outs.sig {
        out_sig.copy_from_slice(sig);
    }
    1
}
