//! The order of the table's rows (C: world_hash_compare).
use super::types::Item;

/// C's comparator: by saved key, -1 / 0 / 1.
pub fn compare(a: &Item, b: &Item) -> i32 {
    if a.saved < b.saved { -1 } else { i32::from(a.saved > b.saved) }
}
