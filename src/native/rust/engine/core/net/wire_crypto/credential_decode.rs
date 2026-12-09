//! The relay credential in a player's configuration: "x4c1:<relay Ed25519 public key, 64 hex>:<slot psk, 64 hex>".
use super::bytes_decode::{is_zero, unhex};
use super::types::{CREDENTIAL_LENGTH, KEY_BYTES};

/// Reads the credential's two keys (C's wc_credential_parse; None = NULL): true when well-formed and both keys are
/// non-zero; on failure the keys may hold the bytes read so far (C's partial writes). A None key ends the process.
pub fn decode_credential(
    s: Option<&[u8]>,
    relay_pk: Option<&mut [u8; KEY_BYTES]>,
    psk: Option<&mut [u8; KEY_BYTES]>,
) -> bool {
    let Some(s) = s.filter(|s| s.len() == CREDENTIAL_LENGTH && &s[..5] == b"x4c1:" && s[69] == b':') else {
        return false;
    };
    let relay_pk = relay_pk.expect("relay_pk");
    if !unhex(relay_pk, &s[5..], KEY_BYTES) {
        return false;
    }
    let psk = psk.expect("psk");
    unhex(psk, &s[70..], KEY_BYTES) && !is_zero(relay_pk) && !is_zero(psk)
}
