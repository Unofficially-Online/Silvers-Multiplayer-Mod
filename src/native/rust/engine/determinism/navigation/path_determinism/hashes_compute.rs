//! The walk's hashes: FNV-1a over bytes, and its step over 64-bit words (C: path_det_fnv, path_det_mix).

/// FNV-1a's prime.
pub const FNV_PRIME: u64 = 1_099_511_628_211;
/// FNV-1a's offset basis.
pub const FNV_BASIS: u64 = 14_695_981_039_346_656_037;
/// The golden-ratio multiplier of the walk hash.
pub const GOLDEN: u64 = 11_400_714_819_323_198_485;
/// The walk hash's seed ("WALKORDE").
pub const WALK_SEED: u64 = u64::from_be_bytes(*b"WALKORDE");
/// The status's hash version (word-wise mixing).
pub const HASH_V: i32 = 2;

/// FNV-1a over bytes.
pub fn fnv(mut hash: u64, data: &[u8]) -> u64 {
    for &byte in data {
        hash ^= u64::from(byte);
        hash = hash.wrapping_mul(FNV_PRIME);
    }
    hash
}

/// FNV-1a's step over one 64-bit word, then a shift mix.
pub fn mix(hash: u64, word: u64) -> u64 {
    let hash = (hash ^ word).wrapping_mul(FNV_PRIME);
    hash ^ (hash >> 29)
}

/// The walk hash's step: add, multiply, shift mix.
pub fn walk_step(walk: u64, value: u64) -> u64 {
    let walk = walk.wrapping_add(value).wrapping_mul(GOLDEN);
    walk ^ (walk >> 29)
}

/// The walk hash's member step: xor, multiply, shift mix.
pub fn walk_member(walk: u64, value: u64) -> u64 {
    let walk = (walk ^ value).wrapping_mul(GOLDEN);
    walk ^ (walk >> 29)
}
