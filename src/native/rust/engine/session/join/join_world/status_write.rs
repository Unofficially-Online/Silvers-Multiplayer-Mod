//! The JOIN status row's join world texts (C's jcw_text, join_nav_fields_text, join_agent_fields_text,
//! join_attn_high_text) and an AGENT record's field as a number (join_agent_field). Each text is written as C's
//! snprintf calls write it, call for call: a call's text cut at the buffer's end and ended by 0, its full length
//! answered, and C's tests on that length (a cut call ends the text) kept as they are.
use x4::c::cstr;

use super::c_api;
use super::records::{AGENT_FLAG_COUNT, AGENT_VALUES, AgentRecord};

/// The capture's timed parts C keeps (C's JCW_MAX, capture/walk.h).
pub const JCW_MAX: usize = 96;
/// The slowest parts the cap_world text shows.
const JCW_SHOWN: usize = 8;
/// The NAV fields counted per field (C's JOIN_NAVF_COUNT, admit/nav.h).
pub const NAVF_COUNT: u32 = 10;
/// The AGENT fields counted per field (C's JOIN_AGENT_FIELDS, flight_1.h).
pub const AGENT_FIELDS: u32 = (AGENT_VALUES + AGENT_FLAG_COUNT + 4) as u32;
/// The level fixes attn_high keeps (C's JOIN_ATTN_HIGH_IDS, admit/attention.h).
pub const ATTN_IDS: u32 = 8;
/// The room attn_high keeps free before another entry (C's `at + 40 < cap`).
const ATTN_ENTRY_ROOM: usize = 40;
/// What UCRT's "%s" prints for a NULL text.
const NULL_TEXT: &[u8] = b"(null)";

/// A separator before every piece but the first (C's `k ? "," : ""`).
fn after(not_first: bool, separator: &'static [u8]) -> &'static [u8] {
    if not_first { separator } else { &[] }
}

/// One snprintf call writing at the start of its bytes.
struct Print<'a> {
    /// The bytes from the call's start to the buffer's end.
    out: &'a mut [u8],
    /// The call's text so far, counted past the end as snprintf's answer is.
    length: usize,
}

impl Print<'_> {
    /// Adds bytes; the text stays ended by 0 inside the buffer.
    fn bytes(&mut self, bytes: &[u8]) -> &mut Self {
        for &byte in bytes {
            if self.length + 1 < self.out.len() {
                self.out[self.length] = byte;
                self.out[self.length + 1] = 0;
            }
            self.length += 1;
        }
        self
    }

    /// Adds `value` in decimal (C's %u / %llu).
    fn decimal(&mut self, value: u64) -> &mut Self {
        let mut digits = [0u8; 20];
        let mut at = digits.len();
        let mut rest = value;
        loop {
            at -= 1;
            digits[at] = b'0' + (rest % 10) as u8;
            rest /= 10;
            if rest == 0 {
                break;
            }
        }
        self.bytes(&digits[at..])
    }

    /// Adds `value` as 16 lower-case hex digits (C's %016llx).
    fn hex16(&mut self, value: u64) -> &mut Self {
        let mut digits = [0u8; 16];
        for (place, digit) in digits.iter_mut().rev().enumerate() {
            let nibble = ((value >> (place * 4)) & 0xf) as u8;
            *digit = if nibble < 10 { b'0' + nibble } else { b'a' + nibble - 10 };
        }
        self.bytes(&digits)
    }

    /// Adds a C text (UCRT's "(null)" for NULL).
    fn text(&mut self, text: Option<&[u8]>) -> &mut Self {
        self.bytes(text.unwrap_or(NULL_TEXT))
    }
}

/// snprintf(out + at, cap - at, ...): `write` writes the call's text; the answer is its full length.
fn print(out: &mut [u8], at: usize, write: impl FnOnce(&mut Print<'_>)) -> usize {
    let rest = out.get_mut(at..).unwrap_or_default();
    if let Some(first) = rest.first_mut() {
        *first = 0;
    }
    let mut call = Print { out: rest, length: 0 };
    write(&mut call);
    call.length
}

/// The text's first byte set to 0 (C's `out[0] = 0`: a buffer of 0 bytes is a fault in both).
fn clear(out: &mut [u8]) {
    out[0] = 0;
}

/// jcw_text: the capture's eight slowest parts, "name:ms" by "," (the first of equal times first); "-" for none.
pub fn capture_world(out: &mut [u8]) {
    let cap = out.len();
    let n = c_api::jcw_count_c() as usize;
    let mut used = [false; JCW_MAX];
    let mut at = 0usize;
    clear(out);
    for k in 0..JCW_SHOWN.min(n) {
        let mut best: Option<usize> = None;
        for (i, taken) in used.iter().enumerate().take(n) {
            if !taken && best.is_none_or(|b| c_api::jcw_us_c(i as u32) > c_api::jcw_us_c(b as u32)) {
                best = Some(i);
            }
        }
        let Some(best) = best else { break };
        used[best] = true;
        let name = cstr(c_api::jcw_name_c(best as u32));
        let ms = c_api::jcw_us_c(best as u32) / 1000;
        let written = print(out, at, |p| {
            p.bytes(after(k > 0, b",")).text(name).bytes(b":").decimal(ms);
        });
        if written >= cap - at {
            break;
        }
        at += written;
    }
    if at == 0 {
        print(out, 0, |p| {
            p.bytes(b"-");
        });
    }
}

/// join_nav_fields_text: the NAV admission's per-field counts by ":" (a cut field ends the text).
pub fn nav_fields(out: &mut [u8]) {
    let cap = out.len();
    let mut used = 0usize;
    clear(out);
    for f in 0..NAVF_COUNT {
        let count = c_api::nav_field_c(f);
        let written = print(out, used, |p| {
            p.bytes(after(f > 0, b":")).decimal(count);
        });
        if written >= cap - used {
            return;
        }
        used += written;
    }
}

/// join_agent_fields_text: "name:records" for every AGENT field that differed, by ","; "-" when none (also when
/// the first one is cut).
pub fn agent_fields(out: &mut [u8]) {
    let cap = out.len();
    let mut used = 0usize;
    clear(out);
    for i in 0..AGENT_FIELDS {
        if used >= cap {
            break;
        }
        let count = c_api::agent_field_c(i);
        if count == 0 {
            continue;
        }
        let name = cstr(c_api::agent_field_name_c(i));
        let first = used == 0;
        let written = print(out, used, |p| {
            p.bytes(after(!first, b",")).text(name).bytes(b":").decimal(count);
        });
        if written >= cap - used {
            break;
        }
        used += written;
    }
    if used == 0 {
        print(out, 0, |p| {
            p.bytes(b"-");
        });
    }
}

/// join_attn_high_text: the kept level fixes at 7 or more, "portable:joiner>session" by ","; "-" for none.
pub fn attn_high(out: &mut [u8]) {
    let cap = out.len();
    let n = c_api::attn_high_count_c();
    if n == 0 {
        print(out, 0, |p| {
            p.bytes(b"-");
        });
        return;
    }
    clear(out);
    let mut at = 0usize;
    let mut i = 0u32;
    while i < n && at + ATTN_ENTRY_ROOM < cap {
        let (portable, from, to) =
            (c_api::attn_high_portable_c(i), c_api::attn_high_from_c(i), c_api::attn_high_to_c(i));
        at += print(out, at, |p| {
            p.bytes(after(i > 0, b","));
            p.hex16(portable).bytes(b":").decimal(u64::from(from)).bytes(b">").decimal(u64::from(to));
        });
        i += 1;
    }
}

/// join_agent_field: field `f` of an AGENT record as a number (values, then flag bytes, then the four counts).
pub fn agent_field(r: &AgentRecord, f: u32) -> u32 {
    let f = f as usize;
    if f < AGENT_VALUES {
        return r.value[f];
    }
    if f < AGENT_VALUES + AGENT_FLAG_COUNT {
        return u32::from(r.flag[f - AGENT_VALUES]);
    }
    let counts = [r.waypoints, r.pending, r.members, r.formation];
    u32::from(counts[f - AGENT_VALUES - AGENT_FLAG_COUNT])
}
