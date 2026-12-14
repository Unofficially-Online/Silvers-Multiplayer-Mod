//! A decimal text's significant digits and decimal exponent (value = 0.d1d2... x 10^exp), the form the joiner's
//! parse hook compares with a double's 17 digits.
use super::types::{DIGITS_MAX, EXPONENT_MAX};

/// The digits and exponent of a plain decimal text.
pub struct Decimal {
    /// Significant digits kept (at most DIGITS_MAX), trailing zeros dropped down to one.
    pub count: u32,
    /// The decimal exponent: digits before the point plus the written exponent.
    pub exponent: i32,
}

// The text is [sign] digits [. digits] [e|E [sign] digits], ended by its end, ';' or ' '. Each significant digit goes
// into `digits` as it is read, also when the text then proves not plain (C writes them as it scans).
/// `text` read as a plain decimal (C's join_precise_digits); None: not plain, or zero (X4's own parser reads those).
pub fn read_digits(text: &[u8], digits: &mut [u8]) -> Option<Decimal> {
    let at = |i: usize| text.get(i).copied().unwrap_or(0);
    let mut p = 0usize;
    let mut kept = 0usize;
    let mut point_seen = false;
    let mut leading = true;
    let mut exponent = 0i32;
    let mut before = 0i32;
    if at(p) == b'-' || at(p) == b'+' {
        p += 1;
    }
    loop {
        let c = at(p);
        if c == b'.' {
            if point_seen {
                return None;
            }
            point_seen = true;
            p += 1;
            continue;
        }
        if !c.is_ascii_digit() {
            break;
        }
        p += 1;
        if leading && c == b'0' {
            if point_seen {
                exponent = exponent.wrapping_sub(1);
            }
            continue;
        }
        leading = false;
        if !point_seen {
            before = before.wrapping_add(1);
        }
        if kept < DIGITS_MAX {
            digits[kept] = c;
            kept += 1;
        }
    }
    if leading {
        return None; // zero: the native parser
    }
    if at(p) == b'e' || at(p) == b'E' {
        let mut sign = 1i32;
        let mut written = 0i32;
        let mut any = false;
        p += 1;
        if at(p) == b'-' || at(p) == b'+' {
            if at(p) == b'-' {
                sign = -1;
            }
            p += 1;
        }
        while at(p).is_ascii_digit() {
            written = written * 10 + i32::from(at(p) - b'0');
            any = true;
            if written > EXPONENT_MAX {
                return None;
            }
            p += 1;
        }
        if !any {
            return None;
        }
        exponent = exponent.wrapping_add(sign * written);
    }
    let end = at(p);
    if end != 0 && end != b';' && end != b' ' {
        return None;
    }
    while kept > 1 && digits[kept - 1] == b'0' {
        kept -= 1;
    }
    Some(Decimal { count: kept as u32, exponent: before.wrapping_add(exponent) })
}
