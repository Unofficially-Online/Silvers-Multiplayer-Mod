//! A match's length and distance as deflate symbols with their extra bits.

/// A symbol and its extra bits.
#[derive(Clone, Copy)]
pub struct Symbol {
    /// The length or distance code.
    pub code: u32,
    /// The extra bits' value.
    pub extra: u32,
    /// How many extra bits.
    pub bits: u32,
}

/// The highest set bit of `x` (not 0) (C's gzd_top_bit).
fn top_bit(x: u32) -> u32 {
    31 - x.leading_zeros()
}

/// The length code 257..285 of a match of `length` 3..258 (C's gzd_len_sym).
pub fn encode_length(length: u32) -> Symbol {
    let y = length.wrapping_sub(3);
    if length == 258 {
        return Symbol { code: 285, extra: 0, bits: 0 };
    }
    if y < 8 {
        return Symbol { code: 257 + y, extra: 0, bits: 0 };
    }
    let top = top_bit(y);
    let sub = (y >> (top - 2)) & 3;
    Symbol { code: 257 + 4 * (top - 1) + sub, extra: y - ((4 | sub) << (top - 2)), bits: top - 2 }
}

/// The distance code 0..29 of a match `distance` back (C's gzd_dist_sym).
pub fn encode_distance(distance: u32) -> Symbol {
    let x = distance.wrapping_sub(1);
    if x < 4 {
        return Symbol { code: x, extra: 0, bits: 0 };
    }
    let top = top_bit(x);
    let odd = (x >> (top - 1)) & 1;
    Symbol { code: 2 * top + odd, extra: x - ((2 | odd) << (top - 1)), bits: top - 1 }
}
