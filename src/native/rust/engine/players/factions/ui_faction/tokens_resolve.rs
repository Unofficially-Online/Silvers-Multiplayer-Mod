//! Tokens: what a create answered the menu, and X4's ID for it (every client the same).
use x4::Ordering::SeqCst;

use super::state::STATE;
use super::types::{Mapping, TOKEN, TOKEN_MASK, TOKENS};

/// The value is one of our tokens (uifac_is_token).
pub fn is_token(value: i32) -> bool {
    (value as u32 & TOKEN_MASK) == TOKEN
}

/// Keeps a token's X4 ID in the ring, the oldest one going (uifac_map_put).
pub fn put(kind: u32, token: u32, id: i32) {
    let next = STATE.map_next.get();
    STATE.map.set_at(next as usize, Mapping { token, id, kind: kind as u8, pad: [0; 3] });
    STATE.map_next.set((next + 1) % TOKENS as u32);
    if STATE.map_count.get() < TOKENS as u32 {
        STATE.map_count.bump();
    }
    STATE.tokens_mapped.fetch_add(1, SeqCst);
}

/// X4's ID of a token of `kind`, the first kept (uifac_map_find).
pub fn find(kind: u32, token: u32) -> Option<i32> {
    for i in 0..STATE.map_count.get() as usize {
        let entry = STATE.map.at(i);
        if entry.token == token && u32::from(entry.kind) == kind {
            return Some(entry.id);
        }
    }
    None
}
