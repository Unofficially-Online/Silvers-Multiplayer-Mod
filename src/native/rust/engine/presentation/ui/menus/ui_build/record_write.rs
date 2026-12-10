//! The record writer (C's writer part): bytes and little-endian numbers into the record, bounds-checked; strings
//! read from the menu's memory and kept once per batch in the pool; a stock struct read whole; a component tagged
//! with its runtime ID and portable check; an array's count. A failure sets the writer's why once and every later
//! write does nothing: nothing lands in the open batch until the record is whole.
use x4::c::Reader;
use x4::mem::Plain;
use x4::{Address, CText};

use super::c_api::{self, Writer};
use super::types::{
    ARRAY_MAX, BATCH_MAX, REF_BYTES, REF_ID, REF_ZERO, STR_NEW, STR_NULL, STRING_MAX, STRINGS_MAX,
};

/// A string of the call with its terminating zero's room.
pub type Text = [u8; STRING_MAX + 1];

/// `data` into the record; "too_long" when it does not fit.
pub fn put(w: &mut Writer, data: &[u8]) {
    if !w.why.is_null() {
        return;
    }
    if data.len() > w.capacity.wrapping_sub(w.n) as usize {
        w.why = CText::of(c"too_long");
        return;
    }
    let at = w.n as usize;
    w.bytes()[at..at + data.len()].copy_from_slice(data);
    w.n += data.len() as u32;
}

/// The low byte of `value`.
pub fn u8(w: &mut Writer, value: u32) {
    put(w, &[value as u8]);
}

/// The low two bytes of `value`, little-endian.
pub fn u16(w: &mut Writer, value: u32) {
    put(w, &(value as u16).to_le_bytes());
}

/// Four bytes, little-endian.
pub fn u32(w: &mut Writer, value: u32) {
    put(w, &value.to_le_bytes());
}

/// Eight bytes, little-endian.
pub fn u64(w: &mut Writer, value: u64) {
    put(w, &value.to_le_bytes());
}

/// The C string at `s` into `out`, read guarded 32 bytes at a time and a byte at a time where a chunk fails: its
/// length; None when it cannot be read or is longer than STRING_MAX.
pub fn string_read(s: Address, out: &mut Text) -> Option<usize> {
    let mut n = 0usize;
    while n <= STRING_MAX {
        let mut chunk = [0u8; 32];
        let mut take = 32;
        if !Reader::GATE.read_into(s.offset(n), &mut chunk) {
            take = 1;
            if !Reader::GATE.read_into(s.offset(n), &mut chunk[..1]) {
                return None;
            }
        }
        for &byte in &chunk[..take] {
            if byte == 0 {
                return Some(n);
            }
            if n >= STRING_MAX {
                return None;
            }
            out[n] = byte;
            n += 1;
        }
    }
    None
}

/// A string argument at `s`: a new literal, NULL (when `nullable`), or the index of an earlier literal of the batch.
pub fn string(w: &mut Writer, s: Address, nullable: bool) {
    if !w.why.is_null() {
        return;
    }
    if s.is_null() {
        if nullable {
            u8(w, STR_NULL);
        } else {
            w.why = CText::of(c"string");
        }
        return;
    }
    let mut text: Text = [0; _];
    let Some(length) = string_read(s, &mut text) else {
        w.why = CText::of(c"string");
        return;
    };
    let text = &text[..length];
    for index in 0..w.strings {
        let at = w.string_at[index as usize] as usize;
        let pool = &w.pool()[at..];
        let known = &pool[..pool.iter().position(|&b| b == 0).unwrap_or(pool.len())];
        if known == text {
            u8(w, index);
            return;
        }
    }
    let used = w.pool_length as usize;
    if w.strings as usize >= STRINGS_MAX || used + length + 1 > BATCH_MAX {
        w.why = CText::of(c"strings");
        return;
    }
    w.string_at[w.strings as usize] = w.pool_length;
    w.strings += 1;
    let pool = w.pool();
    pool[used..used + length].copy_from_slice(text);
    pool[used + length] = 0;
    w.pool_length += length as u32 + 1;
    u8(w, STR_NEW);
    u8(w, length as u32);
    put(w, text);
}

/// The record of ours at `p`, read whole and guarded; None with "memory" when `p` is NULL or unreadable (and None
/// without a read once the record has failed).
pub fn read<T: Plain>(p: Address, w: &mut Writer) -> Option<T> {
    if !w.why.is_null() {
        return None;
    }
    let value = if p.is_null() { None } else { Reader::GATE.read::<T>(p) };
    if value.is_none() {
        w.why = CText::of(c"memory");
    }
    value
}

/// `out.len()` bytes at `p`, read whole and guarded: false with "memory" when `p` is NULL or unreadable (and false
/// without a read once the record has failed).
pub fn read_bytes(p: Address, out: &mut [u8], w: &mut Writer) -> bool {
    if !w.why.is_null() {
        return false;
    }
    if p.is_null() || !Reader::GATE.read_into(p, out) {
        w.why = CText::of(c"memory");
        return false;
    }
    true
}

/// A component argument, tagged: zero (when `optional`), or its runtime ID with its portable check; "unmapped"
/// when it is zero and must not be, or the replay does not know it.
pub fn component(w: &mut Writer, id: u64, optional: bool) {
    if id == 0 {
        if optional {
            u8(w, REF_ZERO);
        } else {
            w.why = CText::of(c"unmapped");
        }
        return;
    }
    if c_api::component_of(id).is_null() || c_api::check_of(id) == 0 {
        w.why = CText::of(c"unmapped");
        return;
    }
    let mut reference = [0u8; REF_BYTES];
    c_api::reference_of(&mut reference, id);
    u8(w, REF_ID);
    put(w, &reference);
}

/// An array's count: the low 32 bits of `value`; 0 with "array" when that is over ARRAY_MAX.
pub fn count(value: u64, w: &mut Writer) -> u32 {
    if value as u32 > ARRAY_MAX {
        if w.why.is_null() {
            w.why = CText::of(c"array");
        }
        return 0;
    }
    value as u32
}
