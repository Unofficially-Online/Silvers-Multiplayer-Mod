//! Whether a double's 17-digit decimal form names given digits: the joiner's parse hook tries strtod's candidate and
//! its neighbours with it.
use super::c_api::{exponent_c, text_e16_c};
use super::types::{DIGITS_MAX, TEXT_BYTES};

/// True when `v`'s "%.16e" digits (trailing zeros dropped) and exponent are these (C's join_precise_names).
pub fn names_digits(v: f64, digits: &[u8], count: u32, exponent: i32) -> bool {
    let mut text = [0u8; TEXT_BYTES];
    if text_e16_c(&mut text, v) <= 0 {
        return false;
    }
    let at = |i: usize| text.get(i).copied().unwrap_or(0);
    let mut mine = [0u8; DIGITS_MAX];
    let mut kept = 0usize;
    let mut p = 0usize;
    if at(p) == b'-' {
        p += 1;
    }
    while at(p) != 0 && at(p) != b'e' {
        if at(p).is_ascii_digit() && kept < DIGITS_MAX {
            mine[kept] = at(p);
            kept += 1;
        }
        p += 1;
    }
    if at(p) != b'e' {
        return false;
    }
    let written = exponent_c(&text[p + 1..]).wrapping_add(1);
    while kept > 1 && mine[kept - 1] == b'0' {
        kept -= 1;
    }
    kept == count as usize && written == exponent && mine[..kept] == digits[..kept]
}
