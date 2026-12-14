//! Randomness for the handshake's seeds and the peer links' NAT instance: the system's preferred generator.

/// Fills `out` from the system's generator (C's gate_crypto_random): false when longer than 4 GiB or refused.
pub fn read_random(out: &mut [u8]) -> bool {
    u32::try_from(out.len()).is_ok() && x4::net::random_bytes(out) >= 0
}
