//! The identity scheme: what was created where (the key) and which one of them (the ID); the macro hash and the
//! digest fold (C's world_created/ids.h, "The identity scheme").
use x4::lockstep::{mix, seed};

use super::state::STATE;
use super::types::{CREATED_BIT, DOMAIN, FNV_BASIS, FNV_PRIME, HASH_MASK, TICK_SHIFT};

/// The key of a creation: its parent's ID, class and macro hash (C's created_key).
pub fn key(parent: u64, r#type: u32, r#macro: u64) -> u64 {
    key_at(parent, r#type, r#macro, 0)
}

/// The key of a creation on the parent's connection named `slot` (its name hash; 0 none: `key`'s value). Siblings of
/// one macro on other connections never share a key, so their IDs never depend on the order X4 made them in.
pub fn key_at(parent: u64, r#type: u32, r#macro: u64, slot: u64) -> u64 {
    seed(DOMAIN, slot, parent, u64::from(r#type), r#macro, 0)
}

/// The ID of the `ordinal`-th creation of `key` in `tick`, with `salt` (C's created_make_id).
pub fn make_id(tick: u64, key: u64, ordinal: u32, salt: u32) -> u64 {
    CREATED_BIT
        | (tick << TICK_SHIFT)
        | (seed(DOMAIN ^ 1, tick, key, u64::from(ordinal), u64::from(salt), 0) & HASH_MASK)
}

/// FNV-1a of a macro name, moved past 0 (no macro) and 1 (unreadable) (C's created_text_hash).
pub fn text_hash(text: &[u8]) -> u64 {
    let mut hash = FNV_BASIS;
    for &byte in text {
        hash ^= u64::from(byte);
        hash = hash.wrapping_mul(FNV_PRIME);
    }
    if hash < 2 { hash + 2 } else { hash }
}

/// Fold three words (their 24 little-endian bytes) into the digest (C's created_fold).
pub fn fold(a: u64, b: u64, c: u64) {
    let mut digest = STATE.digest.get();
    for word in [a, b, c] {
        for byte in word.to_le_bytes() {
            digest ^= u64::from(byte);
            digest = digest.wrapping_mul(FNV_PRIME);
        }
    }
    STATE.digest.set(digest);
}

/// The home slot of a key in a table of `slots` (a power of two) (C's created_home and the maps' start).
pub fn home(key: u64, slots: usize) -> usize {
    (mix(key) as u32 as usize) & (slots - 1)
}
