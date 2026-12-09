//! The received package's line and its values (C's jpctl_line, jpctl_hex64 and the shape checks of
//! jpctl_apply_text).
use super::types::{HEAD_CHARS, LINE_CHARS, WORDS};

/// The first line `name=...` of `lua` (lines end at '\n' or the section's end) copied into `out` with a 0 after it;
/// false without one, with no room for it, or without the section (C's NULL).
pub fn decode_line(name: &[u8], lua: Option<&[u8]>, out: &mut [u8]) -> bool {
    let Some(lua) = lua else {
        return false;
    };
    let mut p = 0;
    while p < lua.len() {
        let eol = lua[p..].iter().position(|&c| c == b'\n').map_or(lua.len(), |i| p + i);
        let line = &lua[p..eol];
        if line.len() > name.len() && line.starts_with(name) && line[name.len()] == b'=' {
            let value = &line[name.len() + 1..];
            if value.len() + 1 > out.len() {
                return false;
            }
            out[..value.len()].copy_from_slice(value);
            out[value.len()] = 0;
            return true;
        }
        p = eol + 1;
    }
    false
}

/// The ship's runtime ID and the words of a whole line `text` (the bytes before its 0); None when its shape is not
/// "v1|<16 hex>|<16 hex per word>", lowercase digits only (C's checks, in C's order).
pub fn decode_words(text: &[u8]) -> Option<(u64, [u64; WORDS])> {
    if !text.starts_with(b"v1|") || text.len() != LINE_CHARS || text[19] != b'|' {
        return None;
    }
    let want = decode_hex64(&text[3..])?;
    let mut words = [0u64; WORDS];
    for (i, word) in words.iter_mut().enumerate() {
        *word = decode_hex64(&text[HEAD_CHARS + 16 * i..])?;
    }
    Some((want, words))
}

/// The value of the 16 lowercase hex digits at the start of `p` (C's jpctl_hex64: uppercase refused).
fn decode_hex64(p: &[u8]) -> Option<u64> {
    let mut x = 0u64;
    for &c in &p[..16] {
        let d = match c {
            b'0'..=b'9' => c - b'0',
            b'a'..=b'f' => c - b'a' + 10,
            _ => return None,
        };
        x = (x << 4) | u64::from(d);
    }
    Some(x)
}
