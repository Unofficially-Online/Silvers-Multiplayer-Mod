//! The census table's rows: saved rows first, then created rows (C: world_hash_item_at, world_hash_changed).
use x4::mem::Plain;
use x4::{RunTable, guard};

use super::state::STATE;
use super::types::Item;

/// Windows' code of an access violation (C's EXCEPTION_ACCESS_VIOLATION).
const ACCESS_VIOLATION: u32 = 0xc000_0005;

/// C's plain read (`write` false) or write at `address` through a NULL pointer: the access violation C's access
/// raises there (code, read/write flag, address), for a caller's guard as C's; no panic crosses into C.
pub fn fault_at(write: bool, address: usize) -> ! {
    // Only a handler that continues the exception (none does) gets past the raise: then the process stops.
    guard::raise_with(ACCESS_VIOLATION, 0, &[usize::from(write), address]);
    panic!("an access violation at {address:#x} was continued")
}

/// The table, or C's fault at element `index` of its NULL base (C indexes the NULL pointer).
fn table<T: Plain>(table: Option<RunTable<T>>, index: usize, write: bool) -> RunTable<T> {
    table.unwrap_or_else(|| fault_at(write, index.wrapping_mul(size_of::<T>())))
}

/// Row `index` of the table as a copy (C: `*world_hash_item_at(index)`).
pub fn item_at(index: u32) -> Item {
    let tables = &STATE.tables;
    if STATE.census.created_count.get() != 0 && index >= STATE.census.count.get() {
        let at = (index - STATE.census.count.get()) as usize;
        table(tables.created.get(), at, false).at(at)
    } else {
        table(tables.items.get(), index as usize, false).at(index as usize)
    }
}

/// Store row `index` of the table (C: writes through `world_hash_item_at(index)`).
pub fn item_set(index: u32, item: Item) {
    let tables = &STATE.tables;
    if STATE.census.created_count.get() != 0 && index >= STATE.census.count.get() {
        let at = (index - STATE.census.count.get()) as usize;
        table(tables.created.get(), at, true).set_at(at, item);
    } else {
        table(tables.items.get(), index as usize, true).set_at(index as usize, item);
    }
}

/// The table index of changed row `i` in the last capture (C: world_hash_changed[i]).
pub fn changed_at(i: u32) -> u32 {
    table(STATE.tables.changed.get(), i as usize, false).at(i as usize)
}

/// Note changed row `i` as table index `index` (C: `world_hash_changed[i] = index`).
pub fn changed_set(i: u32, index: u32) {
    table(STATE.tables.changed.get(), i as usize, true).set_at(i as usize, index);
}

/// The saved rows' table exists (C: world_hash_items != NULL).
pub fn items_ready() -> bool {
    STATE.tables.items.get().is_some()
}

/// The created rows' table exists (C: world_hash_created != NULL).
pub fn created_ready() -> bool {
    STATE.tables.created.get().is_some()
}
