//! The census table's first build: saved rows from the portable identities, a joiner's gone rows, created rows
//! and the SHA-256 streams (C: world_hash_init).
use x4::data::universe_id_map;
use x4::{CText, RunTable, crt, image};

use super::c_api::{
    created_enabled, created_runtime_of, created_take_rows, dock_pins, gone_keys, identities_ready,
    identity_capacity, identity_count, identity_runtime, identity_saved, pin_ok, row_keys,
};
use super::rows_compare::compare;
use super::state::{STATE, stage};
use super::types::{CREATED_MAX, DOMAINS, Item};

/// The pinned bytes of X4's object find, which the census calls for every row.
const FIND_SHA: &core::ffi::CStr = c"de126e38d2532250fc386f851f355cdb4812bf6b4507ace0549728e27505f268";
/// Bytes of the find the pin covers.
const FIND_PIN_BYTES: u32 = 32;

/// Whether the key is a created object's (its high bit).
fn is_created(key: u64) -> bool {
    key >> 63 != 0
}

/// Whether the sorted saved rows [0, count) hold `key`.
fn holds_saved(count: usize, key: u64) -> bool {
    let table = STATE.tables.items.get().expect("world_hash_items");
    table.with(|all| crt::search(&Item::row(0, key), &all[..count], compare).is_some())
}

/// Sort the first `count` rows of `table` by saved key.
fn rows_sort(table: RunTable<Item>, count: usize) {
    table.with_mut(|all| crt::sort(&mut all[..count], compare));
}

/// Take the identities' rows into a table of `count`, sorted; false when the table or the rows fall short.
fn saved_rows_take(count: u32) -> bool {
    let Some(items) = RunTable::<Item>::allocate(count as usize) else {
        STATE.tables.items.set(None);
        return false;
    };
    STATE.tables.items.set(Some(items));
    crate::diagnostics::mem_count::buffer(&STATE.tables.items);
    crate::diagnostics::mem_count::buffer(&STATE.tables.changed);
    crate::diagnostics::mem_count::buffer(&STATE.tables.created);
    for i in 0..identity_capacity() {
        let runtime = identity_runtime(i);
        if runtime != 0 {
            let taken = STATE.census.count.get();
            if taken == count {
                return false;
            }
            items.set_at(taken as usize, Item::row(runtime, identity_saved(i)));
            STATE.census.count.set(taken + 1);
        }
    }
    if STATE.census.count.get() != count {
        return false;
    }
    rows_sort(items, count as usize);
    true
}

/// Add the joiner's gone rows it lacks: the table grows by exactly those; false when the new table fails.
fn gone_rows_add(gone: &[u64], count: u32) -> bool {
    let mut missing = 0u32;
    for &key in gone.iter().filter(|&&key| !is_created(key)) {
        if holds_saved(count as usize, key) {
            STATE.tables.gone_dupes.set(STATE.tables.gone_dupes.get() + 1);
        } else {
            missing += 1;
        }
    }
    if missing == 0 {
        return true;
    }
    let Some(grown) = RunTable::<Item>::allocate((count + missing) as usize) else {
        return false;
    };
    let old = STATE.tables.items.get().expect("world_hash_items");
    old.with(|from| grown.with_mut(|to| to[..count as usize].copy_from_slice(&from[..count as usize])));
    old.release();
    STATE.tables.items.set(Some(grown));
    for &key in gone.iter().filter(|&&key| !is_created(key)) {
        if holds_saved(count as usize, key) {
            continue;
        }
        let at = STATE.census.count.get();
        grown.set_at(at as usize, Item::row(0, key));
        STATE.census.count.set(at + 1);
        STATE.tables.gone_added.set(STATE.tables.gone_added.get() + 1);
    }
    true
}

/// Append an absent row of `key` to the created rows.
fn created_row_add(created: RunTable<Item>, key: u64) {
    let at = STATE.census.created_count.get();
    created.set_at(at as usize, Item::row(0, key));
    STATE.census.created_count.set(at + 1);
}

/// The created rows: a joiner's gone created objects, the rows the session held at T, sorted.
fn created_rows_take(gone: &[u64], gone_created: u32) -> bool {
    stage(c"created_saved_range");
    let count = STATE.census.count.get();
    let items = STATE.tables.items.get().expect("world_hash_items");
    if is_created(items.at(count as usize - 1).saved) {
        return false;
    }
    let created = RunTable::<Item>::allocate(CREATED_MAX as usize);
    STATE.tables.created.set(created);
    let Some(created) = created else {
        return false;
    };
    if gone_created > CREATED_MAX {
        return false;
    }
    for &key in gone.iter().filter(|&&key| is_created(key)) {
        if created_runtime_of(key) != 0 {
            STATE.tables.gone_dupes.set(STATE.tables.gone_dupes.get() + 1);
            continue;
        }
        created_row_add(created, key);
        STATE.tables.gone_added.set(STATE.tables.gone_added.get() + 1);
    }
    let rows = row_keys();
    stage(c"joiner_rows");
    if !rows.is_empty() {
        let taken = created_take_rows(rows);
        if taken < 0 {
            return false;
        }
        STATE.tables.rows_taken.set(taken as u64);
    }
    STATE.tables.rows_left_out.set(0);
    for &key in rows {
        if key != 0 && created_runtime_of(key) == 0 {
            if STATE.census.created_count.get() >= CREATED_MAX {
                return false;
            }
            created_row_add(created, key);
            STATE.tables.rows_left_out.set(STATE.tables.rows_left_out.get() + 1);
        }
    }
    if STATE.census.created_count.get() > 1 {
        rows_sort(created, STATE.census.created_count.get() as usize);
    }
    true
}

/// Open the SHA-256 provider and the row, root and nav-less hash objects.
fn sha_open() -> bool {
    let Some(algorithm) = x4::crypto::Sha256Algorithm::open() else {
        return false;
    };
    STATE.sha.algorithm.set(Some(algorithm));
    let Some(row) = algorithm.create_hash() else {
        return false;
    };
    STATE.sha.row.set(Some(row));
    for slot in 0..DOMAINS {
        let Some(root) = algorithm.create_hash() else {
            return false;
        };
        STATE.sha.roots.set_at(slot, Some(root));
    }
    true
}

/// Build the table at the first capture: saved rows, a joiner's gone rows, created rows, the SHA-256 streams
/// (C: world_hash_init); false with the stage set where it stopped.
pub fn init() -> bool {
    let identities = identity_count();
    if !identities_ready()
        || identities <= 0
        || identities > i64::from(identity_capacity() / 2)
        || !pin_ok(image::address(universe_id_map::function::FIND.rva), FIND_PIN_BYTES, CText::of(FIND_SHA))
        || !dock_pins()
    {
        return false;
    }
    let count = identities as u32;
    let gone = gone_keys();
    let gone_created = gone.iter().filter(|&&key| is_created(key)).count() as u32;
    STATE.tables.gone_added.set(0);
    STATE.tables.gone_dupes.set(0);
    if !saved_rows_take(count) || !gone_rows_add(gone, count) {
        return false;
    }
    let changed = RunTable::<u32>::allocate((STATE.census.count.get() + CREATED_MAX) as usize);
    STATE.tables.changed.set(changed);
    if changed.is_none() {
        return false;
    }
    stage(c"gone_rows");
    if gone_created != 0 && !created_enabled() {
        return false;
    }
    let all = STATE.census.count.get();
    let items = STATE.tables.items.get().expect("world_hash_items");
    rows_sort(items, all as usize);
    let dupes = (1..all as usize).any(|i| items.at(i - 1).saved == items.at(i).saved);
    if dupes {
        return false;
    }
    if created_enabled() && !created_rows_take(gone, gone_created) {
        return false;
    }
    sha_open()
}
