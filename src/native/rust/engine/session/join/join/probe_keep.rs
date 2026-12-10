//! The saver's Lua state: in frame T an armed saver keeps the probe's providers' state (gate.join_lua), written
//! with the package; printable lines only, a missing last newline added, at most 1 MiB.
use x4::crt::CBlock;

use super::c_api::{accept_ui, cap_armed_at, cap_lua_set, issued};

/// The largest text kept (C's 1u << 20).
pub const TEXT_MAX: usize = 1 << 20;

/// C's join_lua_put: `text` (None: NULL or longer than TEXT_MAX) kept as the package's Lua state when this client
/// is an armed saver in frame `tick`; false otherwise, for a byte outside 32..126 but newline, or no heap.
pub fn lua_put(tick: u64, text: Option<&[u8]>) -> bool {
    if !accept_ui() || !cap_armed_at(tick) || issued() != tick {
        return false;
    }
    let Some(text) = text else { return false };
    let length = text.len();
    let mut lines: u32 = 0;
    for &byte in text {
        if byte == b'\n' {
            lines = lines.wrapping_add(1);
        } else if !(32..=126).contains(&byte) {
            return false;
        }
    }
    let close = text.last().is_some_and(|&last| last != b'\n');
    let Some(copy) = CBlock::<u8>::allocate(length + 2) else { return false };
    let mut kept = length;
    copy.with_mut(|bytes| {
        bytes[..length].copy_from_slice(text);
        if close {
            bytes[length] = b'\n';
            kept += 1;
        }
    });
    cap_lua_set(copy, kept, lines.wrapping_add(u32::from(close)));
    true
}
