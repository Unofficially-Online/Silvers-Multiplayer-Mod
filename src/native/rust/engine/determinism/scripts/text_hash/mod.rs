//! Text hash: the 64-bit FNV-1a hash of a C string.
//! It keys a stream by a script's name, so the key is the same on every PC.
//! Used by the saved-Wait RNG (world_wait_rng, ai_wait_rng) and the find RNG; always compiled in, no switch.
//! History: docs/native/history/text_hash.md

mod c_api;

/// FNV-1a's offset basis.
const BASIS: u64 = 14695981039346656037;
/// FNV-1a's prime.
const PRIME: u64 = 1099511628211;

/// The hash of `text` (the string without its NUL).
pub fn hash(text: &[u8]) -> u64 {
    let mut value = BASIS;
    for &byte in text {
        value = (value ^ u64::from(byte)).wrapping_mul(PRIME);
    }
    value
}
