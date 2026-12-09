//! Input records and permits checked against their Ed25519 signatures.
use x4::crypto;

use super::records_encode::{encode_permit_message, encode_record};
use super::types::{KEY_BYTES, PERMIT_MESSAGE_BYTES, RECORD_MAX, SID_BYTES, SIG_BYTES};

/// True when `sig` is the player's valid signature of the record (C's wc_record_verify; None = NULL).
#[allow(clippy::too_many_arguments)]
pub fn verify_record(
    sig: Option<&[u8; SIG_BYTES]>,
    public: Option<&[u8; KEY_BYTES]>,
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
    match (size, sig, public) {
        (1.., Some(sig), Some(public)) => crypto::ed25519_check(sig, public, &m[..size]),
        _ => false,
    }
}

/// True when `sig` is the relay's valid signature of the permit of `tick` (C's wc_permit_verify; None = NULL).
pub fn verify_permit(
    sig: Option<&[u8; SIG_BYTES]>,
    relay_public: Option<&[u8; KEY_BYTES]>,
    sid: Option<&[u8; SID_BYTES]>,
    tick: u64,
    clients: u32,
    lookahead: u32,
    records: Option<&[u8; 32]>,
) -> bool {
    let mut m = [0u8; PERMIT_MESSAGE_BYTES];
    let (Some(sig), Some(relay_public)) = (sig, relay_public) else {
        return false;
    };
    encode_permit_message(Some(&mut m), sid, tick, clients, lookahead, records)
        && crypto::ed25519_check(sig, relay_public, &m)
}
