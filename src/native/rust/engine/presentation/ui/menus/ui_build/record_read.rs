//! The record reader (C's reader part, first half): little-endian numbers and bytes out of a received record,
//! bounds-checked; zeroed room in the arena for the stock structs a call takes (the check pass only walks: it
//! gets the arena's start and writes nothing); string arguments kept once per batch in the slot's pool; tagged
//! components resolved to this client's runtime IDs. A failure sets the reader's why once and every later read
//! answers zero.
use core::ffi::c_char;

use x4::{Address, CText};

use super::c_api::{self, RecordReader};
use super::state::STATE;
use super::types::{
    ARENA_BYTES, REF_BYTES, REF_ID, REF_RESULT, REF_ZERO, Rx, STR_NEW, STR_NULL, STRINGS_MAX,
};

/// The next byte; 0 with "truncated" past the record's end.
pub fn u8(r: &mut RecordReader) -> u32 {
    if !r.why.is_null() {
        return 0;
    }
    if r.at >= r.n {
        r.why = CText::of(c"truncated");
        return 0;
    }
    let byte = r.bytes()[r.at as usize];
    r.at += 1;
    u32::from(byte)
}

/// Two bytes, little-endian.
pub fn u16(r: &mut RecordReader) -> u32 {
    let low = u8(r);
    low | u8(r) << 8
}

/// Four bytes, little-endian.
pub fn u32(r: &mut RecordReader) -> u32 {
    let mut value = 0u32;
    for i in 0..4 {
        value |= u8(r) << (8 * i);
    }
    value
}

/// Eight bytes, little-endian.
pub fn u64(r: &mut RecordReader) -> u64 {
    let mut value = 0u64;
    for i in 0..8 {
        value |= u64::from(u8(r)) << (8 * i);
    }
    value
}

/// `n` bytes into `out` (None: skipped); "truncated" when the record has fewer left.
pub fn bytes(r: &mut RecordReader, out: Option<&mut [u8]>, n: u32) {
    if !r.why.is_null() {
        return;
    }
    if n > r.n.wrapping_sub(r.at) {
        r.why = CText::of(c"truncated");
        return;
    }
    let at = r.at as usize;
    if let Some(out) = out {
        out[..n as usize].copy_from_slice(&r.bytes()[at..at + n as usize]);
    }
    r.at += n;
}

/// The largest raw struct a record carries (the decode's 'P': three floats and three angles).
const RAW_MAX: usize = 24;

/// `n` (at most RAW_MAX) bytes into the arena block at `at` (C's memcpy); skipped when `at` is NULL.
pub fn bytes_to(r: &mut RecordReader, at: Address, n: u32) {
    if !r.why.is_null() || at.is_null() {
        bytes(r, None, n);
        return;
    }
    let mut copy = [0u8; RAW_MAX];
    bytes(r, Some(&mut copy[..n as usize]), n);
    if r.why.is_null() {
        for (i, &byte) in copy[..n as usize].iter().enumerate() {
            at.offset(i).store_plain(byte);
        }
    }
}

/// `n` zeroed bytes of the arena at the run, 16-aligned; the arena's start at the check pass (it only walks);
/// NULL with "arena" when the arena is full (and NULL without a block once the record has failed).
pub fn alloc(r: &mut RecordReader, n: usize) -> Address {
    let need = (n + 15) & !15usize;
    if !r.why.is_null() {
        return Address::NULL;
    }
    if r.run == 0 {
        return c_api::arena_address(0);
    }
    let used = STATE.arena_used.get() as usize;
    if need > ARENA_BYTES.wrapping_sub(used) {
        r.why = CText::of(c"arena");
        return Address::NULL;
    }
    STATE.arena_used.set((used + need) as u32);
    STATE.arena.0.with_mut(|arena| arena[used..used + n].fill(0));
    c_api::arena_address(used)
}

/// A string argument from the batch's pool: a new literal (kept in the slot's pool), NULL (when `nullable`), or an
/// earlier literal by its index; NULL with "string" when it does not fit or is unknown.
pub fn string(r: &mut RecordReader, nullable: bool) -> Address {
    let tag = u8(r);
    if !r.why.is_null() {
        return Address::NULL;
    }
    if tag == STR_NULL {
        if !nullable {
            r.why = CText::of(c"string");
        }
        return Address::NULL;
    }
    if tag == STR_NEW {
        let length = u8(r);
        if !r.why.is_null() || length > r.n.wrapping_sub(r.at) || !pool_room(r.rx(), length) {
            if r.why.is_null() {
                r.why = CText::of(c"string");
            }
            return Address::NULL;
        }
        let at = r.at as usize;
        let mut literal = [0u8; 256];
        literal[..length as usize].copy_from_slice(&r.bytes()[at..at + length as usize]);
        let x = r.rx();
        let used = x.pool_length as usize;
        x.string_at[x.strings as usize] = x.pool_length;
        x.strings += 1;
        for (i, &byte) in literal[..length as usize].iter().enumerate() {
            x.pool[used + i] = byte as c_char;
        }
        x.pool[used + length as usize] = 0;
        x.pool_length += length + 1;
        let text = c_api::pool_address(x, used);
        r.at += length;
        return text;
    }
    let x = r.rx();
    if tag >= x.strings {
        r.why = CText::of(c"string");
        return Address::NULL;
    }
    let at = x.string_at[tag as usize] as usize;
    c_api::pool_address(x, at)
}

/// Room in the slot's pool for one more literal of `length` bytes and its zero.
fn pool_room(x: &Rx, length: u32) -> bool {
    (x.strings as usize) < STRINGS_MAX && (x.pool_length as usize + length as usize) < x.pool.len()
}

/// A tagged component argument of record `record`: (1, ID / zero / an earlier answer), (0, 0) cannot run, (-1, ..)
/// stop; `gone` becomes 1 (gone) or 2 (the earlier answer is missing), else stays.
pub fn component(r: &mut RecordReader, record: u32, gone: &mut i32) -> (i32, u64) {
    let tag = u8(r);
    if !r.why.is_null() {
        return (0, 0);
    }
    if tag == REF_ZERO {
        return (1, 0);
    }
    if tag == REF_RESULT {
        let j = u8(r);
        if r.why.is_null() && j >= record {
            r.why = CText::of(c"reference");
        }
        if !r.why.is_null() || r.run == 0 {
            return (0, 0);
        }
        let x = r.rx();
        let value = if x.ran[j as usize] == 1 { x.results[j as usize] } else { 0 };
        if value == 0 {
            *gone = 2;
        }
        return (1, value);
    }
    if tag != REF_ID {
        r.why = CText::of(c"tag");
        return (0, 0);
    }
    let mut reference = [0u8; REF_BYTES];
    bytes(r, Some(&mut reference), REF_BYTES as u32);
    if !r.why.is_null() || r.run == 0 {
        return (0, 0);
    }
    let mut value = 0u64;
    let resolved = c_api::resolve(&reference, &mut value);
    if resolved < 0 {
        return (-1, value);
    }
    if resolved == 0 {
        *gone = 1;
        value = 0;
    }
    (1, value)
}
