//! Assemble the ASCII envelopes without touching unused capacity in the caller's packet.
use x4::Row;

use super::types::Identity;

/// The platform and all four digests have already passed the fixed-length checks.
pub fn hello(row: &mut Row<'_>, who: &Identity<'_>, digests: [&[u8]; 4]) {
    row.append_text("NGPHELLO|1|").append_chars(who.token);
    row.append_text("|").append_uint(who.slot);
    row.append_text("|").append_chars(who.platform());
    for hash in digests {
        row.append_text("|").append_chars(hash);
    }
}

/// Keep the header on a short write, and never read a frame whose full hex suffix will not fit.
pub fn state(
    row: &mut Row<'_>,
    who: &Identity<'_>,
    real: u64,
    diagnostic: &[u8],
    length: usize,
    byte: impl Fn(usize) -> u8,
) -> i32 {
    row.append_text("NGPSTATE|1|").append_chars(who.token);
    row.append_text("|").append_uint(who.slot);
    row.append_text("|").append_hex64(real);
    row.append_text("|").append_chars(diagnostic).append_text("|");
    if !row.has_room(2 * length) {
        return 0;
    }
    let digits = b"0123456789abcdef";
    for i in 0..length {
        let value = byte(i);
        row.append_char(digits[(value >> 4) as usize]);
        row.append_char(digits[(value & 15) as usize]);
    }
    row.end()
}

/// Completion records carry the tick, both call counts and the restoration bit in decimal.
pub fn done(row: &mut Row<'_>, who: &Identity<'_>, counts: [u32; 4]) {
    row.append_text("NGPDONE|1|").append_chars(who.token);
    row.append_text("|").append_uint(who.slot);
    for count in counts {
        row.append_text("|").append_uint(count);
    }
}
