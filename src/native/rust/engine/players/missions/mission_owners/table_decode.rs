//! Join and continue, the joiner's side: a joiner's table and active missions from the saver's line, armed and
//! still empty. The IDs are the session's, so the cues need not resolve here.
use super::c_api;
use super::claims_set::recount_once;
use super::state::STATE;
use super::types::{FNV_BASIS, FNV_PRIME, OwnerRec, SLOT_ONCE, SLOTS, SLOTS_U32};

/// The value of a lower-case hex digit, 16 for any other byte.
fn hex_value(c: u8) -> u32 {
    match c {
        b'0'..=b'9' => u32::from(c - b'0'),
        b'a'..=b'f' => u32::from(c - b'a' + 10),
        _ => 16,
    }
}

/// One "slot:hexid" list up to the text's end or a '|' into `rows`: how many, None when malformed. Slots
/// first..N, an ID never 0 and never twice; one_per_slot for the active missions (mpp_parse_list).
fn parse_list(
    text: &[u8],
    at: &mut usize,
    first: u32,
    one_per_slot: bool,
    rows: &mut [OwnerRec],
) -> Option<usize> {
    let length = text.len();
    let mut count = 0usize;
    while *at < length && text[*at] != b'|' {
        let mut slot = 0u32;
        let mut id = 0u64;
        let mut digits = 0usize;
        while *at < length && text[*at].is_ascii_digit() && slot < 100 {
            slot = slot * 10 + u32::from(text[*at] - b'0');
            *at += 1;
            digits += 1;
        }
        // A claim may be a first player's (SLOT_ONCE).
        let plain = if one_per_slot { slot } else { slot & !SLOT_ONCE };
        if digits == 0 || plain < first || plain > SLOTS_U32 || *at >= length {
            return None;
        }
        let colon = text[*at];
        *at += 1;
        if colon != b':' {
            return None;
        }
        digits = 0;
        while *at < length && text[*at] != b',' && text[*at] != b'|' {
            let v = hex_value(text[*at]);
            if v > 15 || digits >= 16 {
                return None;
            }
            id = id << 4 | u64::from(v);
            *at += 1;
            digits += 1;
        }
        if digits == 0 || id == 0 || count >= rows.len() {
            return None;
        }
        if rows[..count].iter().any(|row| row.cue == id || (one_per_slot && row.slot == slot)) {
            return None;
        }
        if *at < length && text[*at] == b',' {
            *at += 1;
            if *at == length || text[*at] == b'|' {
                return None; // a trailing comma
            }
        }
        rows[count].cue = id;
        rows[count].slot = slot;
        count += 1;
    }
    Some(count)
}

/// FNV-1a of the text, never 0 (mpp_text_hash).
pub fn text_hash(text: &[u8]) -> u64 {
    let h = text.iter().fold(FNV_BASIS, |h, &b| (h ^ u64::from(b)).wrapping_mul(FNV_PRIME));
    h | 1
}

/// gate.mpp_restore(text): true restored or already admitted by the joiner's admission (mpp_restore).
pub fn restore(text: Option<&[u8]>) -> bool {
    if STATE.admitted_hash.get() != 0
        && let Some(line) = text
        && text_hash(line) == STATE.admitted_hash.get()
    {
        STATE.admitted_hash.set(0);
        return true;
    }
    restore_table(text)
}

/// A joiner's table and active missions from the saver's line: true restored; false refused and nothing kept
/// (mpp_restore_table).
pub fn restore_table(text: Option<&[u8]>) -> bool {
    if c_api::armed() == 0 || STATE.count.get() != 0 || STATE.active_open.get() != 0 {
        return false;
    }
    let Some(text) = text.filter(|text| text.len() >= 4 && text.starts_with(b"v2|")) else {
        return false;
    };
    if (2..=SLOTS).any(|k| STATE.active.at(k) != 0) {
        return false;
    }
    let mut at = 3;
    let count = STATE.restore_rows.with_mut(|rows| parse_list(text, &mut at, 1, false, rows));
    let Some(count) = count else {
        return false;
    };
    if at >= text.len() || text[at] != b'|' {
        return false;
    }
    at += 1;
    let mut active = [OwnerRec::ZERO; SLOTS];
    let Some(actives) = parse_list(text, &mut at, 2, true, &mut active) else {
        return false;
    };
    if at != text.len() {
        return false;
    }
    for i in 0..count {
        STATE.owners.set_at(i, STATE.restore_rows.at(i));
    }
    STATE.count.set(count as u32);
    recount_once();
    for row in &active[..actives] {
        STATE.active.set_at(row.slot as usize, row.cue);
    }
    true
}
