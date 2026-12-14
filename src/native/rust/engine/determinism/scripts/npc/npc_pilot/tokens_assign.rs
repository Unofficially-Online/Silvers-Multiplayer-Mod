//! Context tokens: each context seen gets a local token, its place in the table from 1, while its ID stays
//! with the same address (C's npc_pilot_token).
use core::sync::atomic::Ordering;

use super::state::STATE;
use super::types::{CONTEXTS, Context};

/// The token of the context at `context` with ID `id`; 0 when the ID was seen at another address or the table
/// is full.
pub fn token(context: usize, id: u64) -> u64 {
    let count = STATE.context_count.get() as usize;
    for i in 0..count {
        let entry = STATE.contexts.at(i);
        if entry.context == context && entry.id == id {
            return entry.token;
        }
        if entry.id == id && entry.context != context {
            return 0;
        }
    }
    if count == CONTEXTS {
        STATE.overflows.fetch_add(1, Ordering::SeqCst);
        return 0;
    }
    let token = count as u64 + 1;
    STATE.contexts.set_at(count, Context { context, id, token });
    STATE.context_count.set(count as u32 + 1);
    token
}
