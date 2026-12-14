//! The report's signature: before the report of the completed tick leaves, a NUL and this client's Ed25519
//! signature of (slot, completed tick, own proposal) are appended.
use x4::os;

use crate::core::net::wire_crypto::{BLOB_MAX, SIG_BYTES, encode_record_signature, unhex};

use super::c_api::{clients, completed_tick, elapsed_us, own_proposal, own_slot, window_k};
use super::handshake_resolve::resolve_handshake;
use super::state::STATE;
use super::types::{STOP_INVALID, wipe_copy};

/// Signs the report in `packet` (C's wcg_prepare): unarmed 0, nothing changed; the handshake first (its stop is
/// returned); then NUL and the signature appended, `length` + 65, 0; 106 when it does not fit or fails.
pub fn encode_report_signature(packet: &mut [u8], length: &mut i32) -> u32 {
    let w = &STATE.wcg;
    if w.armed.get() == 0 {
        return 0;
    }
    if w.keyed.get() == 0 {
        let reason = resolve_handshake();
        if reason != 0 {
            return reason;
        }
    }
    let proposal = own_proposal();
    let hex = proposal.len();
    let mut blob = [0u8; BLOB_MAX];
    let mut sig = [0u8; SIG_BYTES];
    if *length < 0
        || *length as usize + 1 + SIG_BYTES >= packet.len()
        || !hex.is_multiple_of(2)
        || hex / 2 > BLOB_MAX
        || !unhex(&mut blob, proposal, hex / 2)
    {
        return STOP_INVALID;
    }
    let begin = os::performance_counter();
    let mut hs = w.hs.get();
    let signed = encode_record_signature(
        Some(&mut sig),
        Some(&hs.sign_sk),
        Some(&w.sid.get()),
        own_slot(),
        clients(),
        window_k(),
        completed_tick(),
        Some(&blob[..hex / 2]),
        hex / 2,
    );
    wipe_copy(&mut hs);
    if !signed {
        return STOP_INVALID;
    }
    let end = os::performance_counter();
    w.sign_us.set(w.sign_us.get().wrapping_add(elapsed_us(begin, end)));
    w.reports.bump();
    let at = *length as usize;
    packet[at] = 0;
    packet[at + 1..at + 1 + SIG_BYTES].copy_from_slice(&sig);
    *length += 1 + SIG_BYTES as i32;
    0
}
