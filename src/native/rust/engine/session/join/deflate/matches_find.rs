//! LZ77 matches through hash chains over a chunk's own window.
use super::types::{HASH_BITS, MAX, NICE, WINDOW};

/// The chain heads (by hash, position + 1, 0 none) and links (by position in the window).
pub struct Chains<'a> {
    /// The newest position + 1 of each hash.
    pub head: &'a mut [u32],
    /// The earlier position + 1 with the same hash, by position modulo the window.
    pub prev: &'a mut [u32],
}

/// The hash of the four bytes at `at` (C's gzd_hash).
fn hash(input: &[u8], at: usize) -> usize {
    let value = u32::from_le_bytes([input[at], input[at + 1], input[at + 2], input[at + 3]]);
    (value.wrapping_mul(2654435761) >> (32 - HASH_BITS)) as usize
}

/// The eight bytes at `at` as one little-endian word (C's memcpy into a uint64_t).
fn word_at(input: &[u8], at: usize) -> u64 {
    let mut word = [0u8; 8];
    word.copy_from_slice(&input[at..at + 8]);
    u64::from_le_bytes(word)
}

/// How many bytes from `a` and `b` are equal, at most `limit` (C's gzd_match: eight bytes a step).
fn match_length(input: &[u8], a: usize, b: usize, limit: u32) -> u32 {
    let mut length = 0u32;
    while length + 8 <= limit {
        let at = length as usize;
        let x = word_at(input, a + at);
        let y = word_at(input, b + at);
        if x != y {
            return length + ((x ^ y).trailing_zeros() >> 3);
        }
        length += 8;
    }
    while length < limit && input[a + length as usize] == input[b + length as usize] {
        length += 1;
    }
    length
}

impl Chains<'_> {
    /// Position `k` put at its hash's chain head (C's gzd_insert).
    pub fn insert(&mut self, input: &[u8], k: usize) {
        let h = hash(input, k);
        self.prev[k & (WINDOW - 1)] = self.head[h];
        self.head[h] = (k as u32).wrapping_add(1);
    }

    /// The longest earlier match for position `i` (put into the chains here), at most `chain` positions tried, one
    /// longer than `beat` only: (its length, its distance), (0, 0) for none (C's gzd_find).
    pub fn find_match(&mut self, input: &[u8], i: usize, chain: u32, beat: u32) -> (u32, u32) {
        let h = hash(input, i);
        let mut candidate = self.head[h];
        self.prev[i & (WINDOW - 1)] = candidate;
        self.head[h] = (i as u32).wrapping_add(1);
        let rest = input.len() - i;
        let limit = if rest < MAX as usize { rest as u32 } else { MAX };
        let mut best = beat;
        let mut distance = 0u32;
        if best >= limit {
            return (0, 0);
        }
        let mut chain = chain;
        while candidate != 0 && chain != 0 {
            let p = (candidate - 1) as usize;
            if p >= i || i - p >= WINDOW {
                break;
            }
            if input[p + best as usize] == input[i + best as usize] {
                let length = match_length(input, p, i, limit);
                if length > best {
                    best = length;
                    distance = (i - p) as u32;
                    if length >= NICE || length == limit {
                        break;
                    }
                }
            }
            candidate = self.prev[p & (WINDOW - 1)];
            chain -= 1;
        }
        (if distance != 0 { best } else { 0 }, distance)
    }
}
