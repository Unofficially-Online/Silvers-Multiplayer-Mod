//! The relay credential armed before the start: "x4c1:<relay public key>:<slot psk>" (gate.wire_crypto).
use x4::crypto;

use crate::core::net::wire_crypto::{KEY_BYTES, decode_credential, verify_selftest};

use super::c_api::{gate_started, wire_version};
use super::state::STATE;

/// Arms the relay path with the credential (C's wcg_configure; None = NULL): true when armed. Before the start
/// only with protocol 3 and a passing self-test; once started only the same credential is accepted.
pub fn arm_credential(credential: Option<&[u8]>) -> bool {
    let mut relay_pk = [0u8; KEY_BYTES];
    let mut psk = [0u8; KEY_BYTES];
    let mut hash = [0u8; 32];
    if !decode_credential(credential, Some(&mut relay_pk), Some(&mut psk)) {
        return false;
    }
    crypto::blake2b(&mut hash, credential.expect("credential"));
    let w = &STATE.wcg;
    let ok = if gate_started() != 0 {
        w.armed.get() != 0 && crypto::equal32(&hash, &w.credential.get())
    } else if wire_version() != 3 || verify_selftest() != 0 {
        false // the RFC known answers before any key is used
    } else {
        w.relay_pk.set(relay_pk);
        w.psk.set(psk);
        w.credential.set(hash);
        w.armed.set(1);
        true
    };
    crypto::wipe(&mut psk);
    ok
}
