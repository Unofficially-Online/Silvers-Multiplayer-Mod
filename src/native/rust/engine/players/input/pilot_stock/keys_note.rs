//! The local keys (C: pilot_stock/focus_keys.h): what this client's own input ran locally (presentation ids:
//! camera, menus, map, targets), for the status: local_keys= the last PSTK_LOCAL_KEYS action and state ids as
//! tick:a|s:id ('*' scripted), local_ranges= the range count, local_pressed= the scripted ones.
use core::sync::atomic::Ordering;

use x4::Row;

use super::c_api::issued_tick;
use super::state::STATE;
use super::types::{KIND_ACTION, KIND_RANGE, LOCAL_KEYS, LocalKey};

/// Notes an id this client ran locally; a range only counts (C: pstk_local_note).
pub fn local_note(kind: u32, id: i32, scripted: bool) {
    if kind == u32::from(KIND_RANGE) {
        STATE.local_ranges.fetch_add(1, Ordering::SeqCst);
        return;
    }
    let count = STATE.local_key_count.get();
    STATE.local_key_count.set(count.wrapping_add(1));
    let at = (count % LOCAL_KEYS as u64) as usize;
    let key = LocalKey {
        tick: issued_tick(),
        id: id as u16,    // C's (uint16_t) cast
        kind: kind as u8, // C's (unsigned char) cast
        scripted: u8::from(scripted),
        pad: [0; 4],
    };
    STATE.local_keys.set_at(at, key);
}

/// The local keys oldest first into `out` (C's text, 0-ended), "-" without any; stops before an entry that does not
/// fit (C: pstk_local_keys_text).
pub fn local_keys_text(out: &mut [u8]) {
    if out.len() < 2 {
        if let Some(end) = out.first_mut() {
            *end = 0;
        }
        return;
    }
    out[0] = b'-';
    out[1] = 0;
    let count = STATE.local_key_count.get();
    let mut used = 0usize;
    for i in count.saturating_sub(LOCAL_KEYS as u64)..count {
        let key = STATE.local_keys.at((i % LOCAL_KEYS as u64) as usize);
        let mut item = [0u8; 48];
        let mut row = Row::begin(&mut item);
        row.append_text(if used > 0 { "," } else { "" })
            .append_u64(key.tick)
            .append_char(b':')
            .append_char(if key.kind == KIND_ACTION { b'a' } else { b's' })
            .append_char(b':')
            .append_hex(u32::from(key.id))
            .append_text(if key.scripted != 0 { "*" } else { "" });
        let n = row.len();
        if n == 0 || used + n + 1 > out.len() {
            break;
        }
        out[used..=used + n].copy_from_slice(&item[..=n]);
        used += n;
    }
}
