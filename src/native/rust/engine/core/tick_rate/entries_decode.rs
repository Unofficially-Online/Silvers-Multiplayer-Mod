//! A permit's rate field (receive time): `~E.N.H` after the window (protocol 4) or the mask (protocol 5).
use core::ffi::c_int;

use super::types::Entry;

/// The canonical decimal (no leading zero) at the start of `text`: the digits used and the value, 0 when none or
/// not canonical or past u64 (C's trate_decimal; `value` is written only when digits were used).
fn decimal(text: &[u8], value: &mut u64) -> usize {
    let mut i = 0;
    let mut v: u64 = 0;
    while i < text.len() && text[i].is_ascii_digit() {
        let digit = u64::from(text[i] - b'0');
        if (i != 0 && text[0] == b'0') || v > (u64::MAX - digit) / 10 {
            return 0;
        }
        v = v * 10 + digit;
        i += 1;
    }
    if i != 0 {
        *value = v;
    }
    i
}

/// The field at the start of `text` into `entry` (zeroed first): 0 when there is none (epoch 0), its length when it
/// is ~E.N.H, -1 when malformed (C's trate_field).
pub fn field(text: &[u8], entry: &mut Entry) -> c_int {
    *entry = Entry::EMPTY;
    if text.is_empty() || text[0] != b'~' {
        return 0;
    }
    let mut values = [0u64; 3];
    let mut at = 1;
    for (i, value) in values.iter_mut().enumerate() {
        if i != 0 {
            if at >= text.len() || text[at] != b'.' {
                return -1;
            }
            at += 1;
        }
        let digits = decimal(&text[at..], value);
        if digits == 0 {
            return -1;
        }
        at += digits;
    }
    if values[0] == 0 || values[1] == 0 || values[2] > 1000 || at > 64 {
        return -1;
    }
    entry.epoch = values[0];
    entry.start = values[1];
    entry.hz = values[2] as u32;
    at as c_int
}
