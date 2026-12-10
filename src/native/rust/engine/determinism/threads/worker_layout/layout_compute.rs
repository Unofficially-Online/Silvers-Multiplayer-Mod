//! X4's own split of W workers into the two batch vectors (C: wlay_split).
use super::types::VECTORS;

/// X4's constructor's split for `w` workers: kind 0 batches, then kind 1 (unsigned arithmetic as X4's).
pub fn compute_layout(w: u32) -> [u32; VECTORS] {
    let a = w.wrapping_sub(1);
    let b = 2u32.wrapping_mul(w) / 3;
    let k1 = if a < b { a } else { b }.max(1);
    [w.wrapping_sub(k1), k1]
}
