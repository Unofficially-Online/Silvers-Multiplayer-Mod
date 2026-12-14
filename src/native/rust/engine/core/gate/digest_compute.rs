//! SHA-256 by Windows' BCrypt as the gate's C makes it: gate.sha256's digest of the probe's declared state
//! (the provider kept open for the process) and the one-off digest of a pin (hash_ok: a provider per call).
use x4::crypto::Sha256Algorithm;

use super::state::STATE;

/// C's hex32: the 32 digest bytes as 64 lowercase hex digits and a 0.
pub fn hex32(raw: &[u8; 32]) -> [u8; 65] {
    const DIGITS: &[u8; 16] = b"0123456789abcdef";
    let mut out = [0u8; 65];
    for (i, byte) in raw.iter().enumerate() {
        out[i * 2] = DIGITS[usize::from(byte >> 4)];
        out[i * 2 + 1] = DIGITS[usize::from(byte & 15)];
    }
    out
}

/// One stream through a one-off hash object of `algorithm`: the digest, None when BCrypt refused a step (the
/// object destroyed either way, as C's `done:` does).
fn stream(algorithm: Sha256Algorithm, bytes: &[u8]) -> Option<[u8; 32]> {
    let hash = algorithm.create_hash_once()?;
    let mut raw = [0u8; 32];
    let ok = hash.update(bytes) && hash.finish(&mut raw);
    hash.destroy();
    ok.then_some(raw)
}

/// hash_ok's digest: a provider opened for this call and closed after it (C's BCryptOpenAlgorithmProvider ..
/// BCryptCloseAlgorithmProvider around the hash); None when BCrypt refused.
pub fn pin_digest(bytes: &[u8]) -> Option<[u8; 32]> {
    let algorithm = Sha256Algorithm::open()?;
    let raw = stream(algorithm, bytes);
    algorithm.close();
    raw
}

/// The longest input digest_hex takes (BCrypt's ULONG length); C answers 0 for more, before reading a byte.
pub const DIGEST_LENGTH_MAX: usize = 0xffff_ffff;

/// C's digest_hex (gate.sha256, UI thread only) for at most DIGEST_LENGTH_MAX bytes: the SHA-256 of `bytes`
/// in hex into `out`; false (out untouched) when BCrypt refused. The provider stays open for the process.
pub fn digest_hex(bytes: &[u8], out: &mut [u8; 65]) -> bool {
    let algorithm = match STATE.digest_alg.get() {
        Some(algorithm) => algorithm,
        None => {
            let Some(algorithm) = Sha256Algorithm::open() else {
                return false;
            };
            STATE.digest_alg.set(Some(algorithm));
            algorithm
        }
    };
    match stream(algorithm, bytes) {
        Some(raw) => {
            *out = hex32(&raw);
            true
        }
        None => false,
    }
}
