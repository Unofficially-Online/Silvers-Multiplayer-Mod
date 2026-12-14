//! The saver's line "v1|<ship's runtime ID>|<the words>" (C's jpctl_state), each value 16 lowercase hex digits.
use core::ffi::c_int;

use super::c_api::pctl_offset;
use super::controller_read::read_controller;
use super::types::{STATE_CAPACITY_MIN, WORDS};

/// The line into `out`, 0-terminated: its length, or 0 without X4's controller, room or a readable word (then
/// `out` may be partly written, as C's).
pub fn encode_line(out: &mut [u8]) -> c_int {
    let Some((controller, runtime)) = read_controller() else {
        return 0;
    };
    if out.len() < STATE_CAPACITY_MIN {
        return 0;
    }
    let mut at = write_text(out, 0, b"v1|");
    at = write_hex64(out, at, runtime);
    at = write_text(out, at, b"|");
    for i in 0..WORDS {
        let Some(word) = controller.offset(usize::from(pctl_offset(i as u32))).read::<u64>() else {
            return 0;
        };
        at = write_hex64(out, at, word);
        if at >= out.len() {
            return 0;
        }
    }
    at as c_int
}

/// `value` as C's "%016llx" at `at` (snprintf into the rest of `out`): the new end.
fn write_hex64(out: &mut [u8], at: usize, value: u64) -> usize {
    let mut digits = [0u8; 16];
    for (i, digit) in digits.iter_mut().enumerate() {
        *digit = b"0123456789abcdef"[((value >> (60 - 4 * i)) & 0xf) as usize];
    }
    write_text(out, at, &digits)
}

/// `text` at `at` as one snprintf into the rest of `out` (cut to the room, 0 after it): the end snprintf counts.
fn write_text(out: &mut [u8], at: usize, text: &[u8]) -> usize {
    let room = out.len().saturating_sub(at);
    if room != 0 {
        let n = text.len().min(room - 1);
        out[at..at + n].copy_from_slice(&text[..n]);
        out[at + n] = 0;
    }
    at + text.len()
}
