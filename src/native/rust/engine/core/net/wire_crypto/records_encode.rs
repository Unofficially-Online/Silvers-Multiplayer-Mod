//! Input records and permits written and signed. A record: "X4MP input v1" | sid | slot clients lookahead 0 |
//! tick (LE) | blob length (LE16) | blob. A permit message: "X4MP permit v1" | sid | tick (LE) | clients lookahead
//! 0 0 | source tick (LE, all ones for none) | the records hash.
use x4::crypto::{self, crypto_blake2b_ctx};

use super::bytes_encode::{write_domain, write_le16, write_le64};
use super::types::{
    BLOB_MAX, LOOKAHEAD_MAX, NO_SOURCE, PERMIT_MESSAGE_BYTES, RECORD_HEAD, RECORD_MAX, SID_BYTES, SIG_BYTES,
    SLOTS_MAX,
};

/// The record a player signs into `out`: its length, or 0 refused (C's wc_record; None = NULL; `blob` None with
/// n > 0 refuses).
#[allow(clippy::too_many_arguments)]
pub fn encode_record(
    out: Option<&mut [u8; RECORD_MAX]>,
    sid: Option<&[u8; SID_BYTES]>,
    slot: u32,
    clients: u32,
    lookahead: u32,
    tick: u64,
    blob: Option<&[u8]>,
    n: usize,
) -> usize {
    let (Some(out), Some(sid)) = (out, sid) else {
        return 0;
    };
    if !(2..=SLOTS_MAX).contains(&clients)
        || !(1..=clients).contains(&slot)
        || lookahead > LOOKAHEAD_MAX
        || n > BLOB_MAX
        || (blob.is_none() && n != 0)
    {
        return 0;
    }
    write_domain(out, b"X4MP input v1");
    out[16..32].copy_from_slice(sid);
    out[32] = slot as u8;
    out[33] = clients as u8;
    out[34] = lookahead as u8;
    out[35] = 0;
    write_le64(&mut out[36..], tick);
    write_le16(&mut out[44..], n);
    if n != 0 {
        out[RECORD_HEAD..RECORD_HEAD + n].copy_from_slice(&blob.unwrap_or(&[])[..n]);
    }
    RECORD_HEAD + n
}

/// Signs the record with the player's secret key into `sig` (C's wc_record_sign): false when the record is
/// refused or `sig`/`secret` is None.
#[allow(clippy::too_many_arguments)]
pub fn encode_record_signature(
    sig: Option<&mut [u8; SIG_BYTES]>,
    secret: Option<&[u8; 64]>,
    sid: Option<&[u8; SID_BYTES]>,
    slot: u32,
    clients: u32,
    lookahead: u32,
    tick: u64,
    blob: Option<&[u8]>,
    n: usize,
) -> bool {
    let mut m = [0u8; RECORD_MAX];
    let size = encode_record(Some(&mut m), sid, slot, clients, lookahead, tick, blob, n);
    let (Some(sig), Some(secret)) = (sig, secret) else {
        return false;
    };
    if size == 0 {
        return false;
    }
    crypto::ed25519_sign(sig, secret, &m[..size]);
    true
}

/// The tick whose proposals the permit of `tick` carries: tick - 1 - lookahead, NO_SOURCE for tick <= lookahead
/// (C's wc_permit_source).
pub fn compute_permit_source(tick: u64, lookahead: u32) -> u64 {
    if tick > u64::from(lookahead) { tick - 1 - u64::from(lookahead) } else { NO_SOURCE }
}

/// Starts a permit's records hash: BLAKE2b-256 over "X4MP records v1" (C's wc_records_begin).
pub fn encode_records_begin(h: &mut crypto_blake2b_ctx) {
    let mut d = [0u8; 16];
    write_domain(&mut d, b"X4MP records v1");
    h.init(32);
    h.update(&d);
}

/// Hashes one slot on: blob length (LE16) | blob | the slot's signature (C's wc_records_slot).
pub fn encode_records_slot(h: &mut crypto_blake2b_ctx, blob: &[u8], sig: &[u8; SIG_BYTES]) {
    let mut length = [0u8; 2];
    write_le16(&mut length, blob.len());
    h.update(&length);
    if !blob.is_empty() {
        h.update(blob);
    }
    h.update(sig);
}

/// Ends the records hash into `out` (C's wc_records_end).
pub fn encode_records_end(h: &mut crypto_blake2b_ctx, out: &mut [u8; 32]) {
    h.finish(out);
}

/// The permit message of `tick` into `m` (C's wc_permit_message; None = NULL): false refused.
pub fn encode_permit_message(
    m: Option<&mut [u8; PERMIT_MESSAGE_BYTES]>,
    sid: Option<&[u8; SID_BYTES]>,
    tick: u64,
    clients: u32,
    lookahead: u32,
    records: Option<&[u8; 32]>,
) -> bool {
    let (Some(m), Some(sid), Some(records)) = (m, sid, records) else {
        return false;
    };
    if tick == 0 || !(2..=SLOTS_MAX).contains(&clients) || lookahead > LOOKAHEAD_MAX {
        return false;
    }
    write_domain(m, b"X4MP permit v1");
    m[16..32].copy_from_slice(sid);
    write_le64(&mut m[32..], tick);
    m[40] = clients as u8;
    m[41] = lookahead as u8;
    m[42] = 0;
    m[43] = 0;
    write_le64(&mut m[44..], compute_permit_source(tick, lookahead));
    m[52..84].copy_from_slice(records);
    true
}

/// The relay signs the permit of `tick` into `sig` (C's wc_permit_sign): false refused.
pub fn encode_permit_signature(
    sig: Option<&mut [u8; SIG_BYTES]>,
    relay_secret: Option<&[u8; 64]>,
    sid: Option<&[u8; SID_BYTES]>,
    tick: u64,
    clients: u32,
    lookahead: u32,
    records: Option<&[u8; 32]>,
) -> bool {
    let mut m = [0u8; PERMIT_MESSAGE_BYTES];
    let (Some(sig), Some(relay_secret)) = (sig, relay_secret) else {
        return false;
    };
    if !encode_permit_message(Some(&mut m), sid, tick, clients, lookahead, records) {
        return false;
    }
    crypto::ed25519_sign(sig, relay_secret, &m);
    true
}
