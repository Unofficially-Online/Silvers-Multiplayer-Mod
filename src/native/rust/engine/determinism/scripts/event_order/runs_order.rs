//! Order runs by time, class, ID, source address and original index. The last tie-breaker makes
//! the order total. Hash each word in little-endian byte order as in the native pass.
use core::cmp::Ordering;

use super::types::{CREATED, HASH_PRIME, NONE, RUNTIME, Run, SAVED};

/// A monotone key for finite doubles with a fixed place for each NaN bit pattern.
pub fn time_key(bits: u64) -> u64 {
    if bits & (1 << 63) != 0 { !bits } else { bits | (1 << 63) }
}

/// Saved keys precede created keys, then runtime IDs and cleared runs.
pub fn rank(klass: u32) -> u32 {
    match klass {
        CREATED => 1,
        SAVED => 0,
        other => other.wrapping_add(1),
    }
}

/// Runtime and cleared runs lack a portable identity.
pub fn is_local(klass: u32) -> bool {
    klass == RUNTIME || klass == NONE
}

/// Compare each field in priority order through the first entry index.
pub fn compare(x: &Run, y: &Run) -> Ordering {
    if x.time != y.time {
        return x.time.cmp(&y.time);
    }
    if x.klass != y.klass {
        return if rank(x.klass) < rank(y.klass) { Ordering::Less } else { Ordering::Greater };
    }
    if x.id != y.id {
        return x.id.cmp(&y.id);
    }
    if x.source != y.source {
        return x.source.cmp(&y.source);
    }
    x.first.cmp(&y.first)
}

/// FNV-1a 64 of a word's eight little-endian bytes from `hash` (C's event_order_fnv of a uint64_t).
pub fn fnv_word(hash: u64, word: u64) -> u64 {
    word.to_le_bytes().iter().fold(hash, |h, &b| (h ^ u64::from(b)).wrapping_mul(HASH_PRIME))
}
