//! A watched saved key joins the sorted watch list before the first capture (C: world_hash_watch_add).
use super::state::STATE;
use super::types::{WATCH_MAX, Watch};

/// Add the 16 lowercase hex digits `text` as a watch; false for a bad or zero key, a duplicate, a full list or
/// after the first capture.
pub fn add(text: Option<&[u8]>, length: usize) -> bool {
    let count = STATE.watch_count.get() as usize;
    let Some(text) = text else {
        return false;
    };
    if length != 16 || STATE.census.scans.get() != 0 || count == WATCH_MAX {
        return false;
    }
    let mut saved: u64 = 0;
    for &c in &text[..16] {
        let digit = match c {
            b'0'..=b'9' => u64::from(c - b'0'),
            b'a'..=b'f' => u64::from(c - b'a' + 10),
            _ => return false,
        };
        saved = (saved << 4) | digit;
    }
    if saved == 0 {
        return false;
    }
    let mut pos = 0;
    while pos < count && STATE.watches.at(pos).saved < saved {
        pos += 1;
    }
    if pos < count && STATE.watches.at(pos).saved == saved {
        return false;
    }
    for i in (pos..count).rev() {
        STATE.watches.set_at(i + 1, STATE.watches.at(i));
    }
    STATE.watches.set_at(pos, Watch { saved, ..Watch::EMPTY });
    STATE.watch_count.set(count as u32 + 1);
    true
}
