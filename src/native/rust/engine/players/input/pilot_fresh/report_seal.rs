//! The seal: right before a tick's report is written, its cursor bytes are replaced by a fresh read.
use super::c_api::{
    local_at, pnat_is_live, pstk_capturing, pstk_focused, pstk_local_active, unhex, wire_adaptive,
};
use super::cursor_read::cursor_read;
use super::state::STATE;
use super::types::{CURSOR_AT, CURSOR_BYTES, FLAG_CURSOR, FLAGS_AT, RING};

/// A section of the proposal's mux header: its tag, and the proposal's own marks (ours).
const MUX_MARK: u8 = 0x4d;
/// The mux version.
const MUX_VERSION: u8 = 1;
/// The tag of the stock section.
const STOCK_TAG: u8 = 0x53;
/// Hex characters of one section header (tag and size, two bytes).
const HEADER_CHARS: usize = 4;
/// Hex characters of one byte.
const CHARS_PER_BYTE: usize = 2;
/// The hex digits of the proposal's text.
const HEX_DIGITS: &[u8; 16] = b"0123456789abcdef";

/// Two bytes from the four hex characters at `at` of the proposal.
fn header_at(blob: &[u8], at: usize) -> Option<[u8; 2]> {
    let mut bytes = [0u8; 2];
    let mut n = 0;
    if unhex(&blob[at..at + HEADER_CHARS], &mut bytes, &mut n) { Some(bytes) } else { None }
}

/// Where the stock section's bytes start in a mux proposal (hex) when it holds `size` bytes, or 0.
pub fn section_find(blob: &[u8], size: u32) -> usize {
    let length = blob.len();
    if length < HEADER_CHARS || !length.is_multiple_of(2) {
        return 0;
    }
    match header_at(blob, 0) {
        Some([MUX_MARK, MUX_VERSION]) => {}
        _ => return 0,
    }
    let mut at = HEADER_CHARS;
    while at + HEADER_CHARS <= length {
        let Some([tag, bytes]) = header_at(blob, at) else {
            return 0;
        };
        if bytes == 0 || CHARS_PER_BYTE * usize::from(bytes) > length - at - HEADER_CHARS {
            return 0;
        }
        if tag == STOCK_TAG {
            return if u32::from(bytes) == size { at + HEADER_CHARS } else { 0 };
        }
        at += HEADER_CHARS + CHARS_PER_BYTE * usize::from(bytes);
    }
    0
}

/// The bytes of three float32 values, little-endian, as pilot stock encodes them.
fn cursor_encode(fresh: [f32; 3]) -> [u8; CURSOR_BYTES] {
    let mut bytes = [0u8; CURSOR_BYTES];
    for (i, value) in fresh.iter().enumerate() {
        bytes[4 * i..4 * i + 4].copy_from_slice(&value.to_bits().to_le_bytes());
    }
    bytes
}

/// Right before the report of `tick` is written: `blob` gives its proposal (hex text, edited in place) where C
/// takes its strlen (pfresh_seal); the fresh cursor goes into pilot stock's record of the tick and the proposal.
pub fn seal<'a>(tick: u64, blob: impl FnOnce() -> &'a mut [u8]) {
    if !STATE.on.is_set()
        || !wire_adaptive()
        || tick == 0
        || !pstk_capturing()
        || !pnat_is_live()
        || STATE.tick.get() != tick
        || pstk_local_active() != 1
    {
        return;
    }
    let local = local_at((tick % RING) as u32);
    if local.used.get() == 0 || local.capture.get() != tick || local.bytes.at(FLAGS_AT) & FLAG_CURSOR == 0 {
        return;
    }
    let blob = blob();
    let length = local.length.get() as usize;
    let at = section_find(blob, local.length.get());
    let mut there = [0u8; super::types::BYTES_MAX];
    let mut n = 0;
    if at == 0
        || !unhex(&blob[at..at + CHARS_PER_BYTE * length], &mut there, &mut n)
        || there[..length] != local.bytes.get()[..length]
    {
        STATE.refused.set(STATE.refused.get() + 1);
        return;
    }
    let fresh = if pstk_focused() { cursor_read() } else { None };
    let Some(fresh) = fresh else {
        STATE.refused.set(STATE.refused.get() + 1);
        return;
    };
    STATE.read.set(STATE.read.get() + 1);
    let bytes = cursor_encode(fresh);
    // C compares with the record as the cursor read left it, not as it was before.
    if bytes[..] == local.bytes.get()[CURSOR_AT..CURSOR_AT + CURSOR_BYTES] {
        return;
    }
    for (i, byte) in bytes.iter().enumerate() {
        local.bytes.set_at(CURSOR_AT + i, *byte);
    }
    for (i, byte) in bytes.iter().enumerate() {
        blob[at + 8 + CHARS_PER_BYTE * i] = HEX_DIGITS[usize::from(byte >> 4)];
        blob[at + 9 + CHARS_PER_BYTE * i] = HEX_DIGITS[usize::from(byte & 15)];
    }
    STATE.changed.set(STATE.changed.get() + 1);
}
