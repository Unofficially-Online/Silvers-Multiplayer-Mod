//! The slot table: open addressing over a Fibonacci hash of the slot number.
use x4::OwnTable;

use super::types::{Entry, FIBONACCI, TABLE, TABLE_BITS};

/// The index of `slot`'s entry: the entry holding it, or the first free one after its hash (C's ma_find).
pub fn find(table: OwnTable<Entry, TABLE>, slot: u32) -> usize {
    let mut at = (slot.wrapping_mul(FIBONACCI) >> (32 - TABLE_BITS)) as usize;
    loop {
        let entry = table.at(at);
        if entry.used == 0 || entry.slot == slot {
            return at;
        }
        at = (at + 1) & (TABLE - 1);
    }
}
