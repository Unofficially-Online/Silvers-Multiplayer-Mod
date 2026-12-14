//! The ids refused while live: one bit per kind and id, set from the C table of refused ids at arming, and each
//! refused id's name for the refusal log.
use x4::CText;

use super::c_api::*;
use super::types::KINDS;

/// Ids from 0 below this have a bit (C's `id < 512`).
const ID_LIMIT: i32 = 512;

/// pnat_blocked(kind, id): the id of this kind is refused while live.
pub fn blocked(kind: u32, id: i32) -> bool {
    kind < KINDS
        && (0..ID_LIMIT).contains(&id)
        && (block_word(kind, id as u32 >> 5) >> (id as u32 & 31)) & 1 != 0
}

/// pnat_name(kind, id): the refused id's name in the table, "?" for another.
pub fn name(kind: u32, id: u32) -> CText {
    for i in 0..blocked_count() {
        if blocked_kind(i) == kind && blocked_id(i) == id {
            return blocked_name(i);
        }
    }
    CText::of(c"?")
}

/// pnat_tables: the bits cleared, then one set for every row of the table, in its order.
pub fn write_bits() {
    clear_block_bits();
    for i in 0..blocked_count() {
        let (kind, id) = (blocked_kind(i), blocked_id(i));
        set_block_word(kind, id >> 5, block_word(kind, id >> 5) | 1 << (id & 31));
    }
}
