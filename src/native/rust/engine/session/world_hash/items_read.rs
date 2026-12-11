//! The census table's rows: saved rows first, then created rows (C: world_hash_item_at, world_hash_changed).
use super::state::STATE;
use super::types::Item;

/// Row `index` of the table as a copy (C: `*world_hash_item_at(index)`).
pub fn item_at(index: u32) -> Item {
    let tables = &STATE.tables;
    if STATE.census.created_count.get() != 0 && index >= STATE.census.count.get() {
        let created = tables.created.get().expect("world_hash_created");
        created.at((index - STATE.census.count.get()) as usize)
    } else {
        tables.items.get().expect("world_hash_items").at(index as usize)
    }
}

/// Store row `index` of the table (C: writes through `world_hash_item_at(index)`).
pub fn item_set(index: u32, item: Item) {
    let tables = &STATE.tables;
    if STATE.census.created_count.get() != 0 && index >= STATE.census.count.get() {
        let created = tables.created.get().expect("world_hash_created");
        created.set_at((index - STATE.census.count.get()) as usize, item);
    } else {
        tables.items.get().expect("world_hash_items").set_at(index as usize, item);
    }
}

/// The table index of changed row `i` in the last capture (C: world_hash_changed[i]).
pub fn changed_at(i: u32) -> u32 {
    STATE.tables.changed.get().expect("world_hash_changed").at(i as usize)
}

/// The saved rows' table exists (C: world_hash_items != NULL).
pub fn items_ready() -> bool {
    STATE.tables.items.get().is_some()
}

/// The created rows' table exists (C: world_hash_created != NULL).
pub fn created_ready() -> bool {
    STATE.tables.created.get().is_some()
}
