//! Saved-value syntax, including the reader's end cursor and its write-on-error flag.
use super::decimal_round::{DOUBLE, Format, SINGLE};
use core::ffi::c_char;
use x4::ffi::{get, put};

/// Read only up to the reader's stop byte, even when other fields follow in the same buffer.
struct Cursor {
    /// Current input position.
    at: *const u8,
    /// The separator can be NUL or even a character in the numeric grammar.
    sep: u8,
}

impl Cursor {
    /// Inspect the current character.
    fn byte(&self) -> u8 {
        get(self.at)
    }

    /// Advance past one non-NUL character.
    fn next(&mut self) {
        self.at = self.at.wrapping_add(1);
    }

    /// Consume a separator unless it is also the string terminator.
    fn finish(&mut self) {
        if self.byte() != 0 {
            self.next();
        }
    }

    /// Skip an entire slash comment, including embedded separators.
    fn comment(&mut self) {
        while !matches!(self.byte(), 0 | b'\n') {
            self.next();
        }
    }

    /// Skip a hash field including its separator.
    fn hash(&mut self) {
        self.next();
        while self.byte() != 0 && self.byte() != self.sep {
            self.next();
        }
        self.finish();
    }

    /// Parse the wrapping exponent, including percent binary and a trailing point with zeros.
    fn exponent(&mut self) -> Option<i32> {
        let mut sign = None;
        let mut digits = false;
        let mut radix = 10;
        let mut value = 0_u32;
        while self.byte() != 0 && self.byte() != self.sep {
            match self.byte() {
                b' ' | b'\t' | b'\n' | b'\r' => self.next(),
                b'/' => self.comment(),
                b'.' => {
                    self.next();
                    while self.byte() == b'0' {
                        self.next();
                    }
                    if self.byte() != self.sep && self.byte() != 0 {
                        return None;
                    }
                }
                c @ (b'+' | b'-') if !digits && sign.is_none() => {
                    sign = Some(c == b'-');
                    self.next();
                }
                b'%' if !digits => {
                    radix = 2;
                    self.next();
                }
                b'#' if !digits => {
                    self.hash();
                    return Some(0);
                }
                c @ b'0'..=b'9' => {
                    if radix == 2 && (sign.is_some() || c > b'1') {
                        return None;
                    }
                    value = value.wrapping_mul(radix).wrapping_add(u32::from(c - b'0'));
                    digits = true;
                    self.next();
                }
                _ => return None,
            }
        }
        if !digits {
            return None;
        }
        self.finish();
        Some(if sign == Some(true) { value.wrapping_neg() } else { value } as i32)
    }

    /// Return magnitude and sign, distinguishing a missing field from a failed conversion.
    fn number(&mut self, format: &Format) -> Result<(u64, bool), Failure> {
        let mut digits = [0; 800];
        let (mut kept, mut exponent) = (0, 0_i64);
        let (mut any, mut point, mut negative, mut sticky) = (false, false, false, false);
        if self.byte() == self.sep {
            return Err(Failure::Missing);
        }
        while !matches!(self.byte(), 0 | b'e' | b'E') && self.byte() != self.sep {
            match self.byte() {
                b' ' | b'\t' | b'\n' | b'\r' => self.next(),
                b'/' => self.comment(),
                b'#' if !any => {
                    self.hash();
                    return Ok((0, false));
                }
                b'.' if !point => {
                    point = true;
                    self.next();
                }
                b'-' if !any && !negative => {
                    negative = true;
                    self.next();
                }
                c @ b'0'..=b'9' => {
                    any = true;
                    let digit = c - b'0';
                    if kept < digits.len() {
                        if kept != 0 || digit != 0 {
                            digits[kept] = digit;
                            kept += 1;
                        }
                        exponent -= i64::from(point);
                    } else {
                        sticky |= digit != 0;
                        exponent += i64::from(!point);
                    }
                    self.next();
                }
                _ => return Err(Failure::Invalid),
            }
        }
        if !any {
            return Err(Failure::Missing);
        }
        if matches!(self.byte(), b'e' | b'E') {
            self.next();
            exponent += i64::from(self.exponent().ok_or(Failure::Invalid)?);
        } else {
            self.finish();
        }
        Ok((format.magnitude(&digits[..kept], exponent, sticky), negative))
    }
}

/// Missing digits yield positive zero, malformed text yields the caller's fallback.
enum Failure {
    /// No number at the beginning of the field.
    Missing,
    /// Unexpected character or malformed exponent.
    Invalid,
}

/// Write optional outputs exactly once, leaving end alone for NULL and error alone for success.
fn parse(
    text: *const c_char,
    separator: u8,
    end: *mut *const c_char,
    error: *mut u8,
    fallback: u64,
    format: &Format,
    sign: u32,
) -> u64 {
    if text.is_null() {
        put(error, 1);
        return fallback;
    }
    let mut cursor = Cursor { at: text.cast(), sep: separator };
    let number = cursor.number(format);
    put(end, cursor.at.cast());
    match number {
        Ok((bits, negative)) => bits | (u64::from(negative) << sign),
        Err(reason) => {
            put(error, 1);
            match reason {
                Failure::Missing => 0,
                Failure::Invalid => fallback,
            }
        }
    }
}

x4::c_api_function!([] rs_x4pd parse64(text: *const c_char, separator: u8, end: *mut *const c_char,
    error: *mut u8, fallback: f64) -> f64 =
    f64::from_bits(parse(text, separator, end, error, fallback.to_bits(), &DOUBLE, 63)));

x4::c_api_function!([] rs_x4pd parse32(text: *const c_char, separator: u8, end: *mut *const c_char,
    error: *mut u8, fallback: f32) -> f32 =
    f32::from_bits(parse(text, separator, end, error, u64::from(fallback.to_bits()), &SINGLE, 31) as u32));
