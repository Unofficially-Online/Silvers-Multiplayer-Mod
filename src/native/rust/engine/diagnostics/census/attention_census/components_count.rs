//! Arming and one count of the whole component registry.
use x4::data::component_registry::proposed::{BUCKET_FLAGS, BUCKET_SIZE, SLOT_LIVE};
use x4::data::universe_id_map::proposed::{BLOCK_COUNT, ENTRIES_PER_BUCKET};
use x4::data::{component, component_registry, universe_id};
use x4::{Address, crt, float, image, math, os};

use super::sectors_find::{fault, hash, sector_of};
use super::state::{
    CLASSES, LEVELS, NO_CLASS, NO_ENTRY, NO_PAIR, NO_SECTOR, PAIR_FIRST_LEVEL, PAIRS, Pair, STATE,
};
use super::x4_needs::{BUCKET_OBJECT_BYTES, LIFECYCLE_DEAD, SLOT_FLAGS_FIRST_BIT, SLOT_FLAGS_WIDTH};

/// Fewest ticks between two counts.
const EVERY_MIN: f64 = 30.0;
/// Most ticks between two counts.
const EVERY_MAX: f64 = 100_000.0;
/// Multiplier of the class-by-sector hash key.
const PAIR_KEY_FACTOR: u64 = 31;

/// gate.attention_census(N): a count every N ticks, N a whole number 30..100000.
pub fn arm(every: f64) -> bool {
    if !math::isfinite(every) || !(EVERY_MIN..=EVERY_MAX).contains(&every) || float::floor(every) != every {
        return false;
    }
    STATE.every.set(float::to_u32_c(every));
    true
}

/// One component into the class table (counted as full when the table is).
fn count_class(vtable: usize, level: usize) {
    let mut h = hash(vtable as u64, CLASSES as u32 - 1);
    let mut n = 0usize;
    loop {
        let entry = STATE.classes.at(h as usize);
        if n == CLASSES || (entry.vtable == 0 && STATE.class_count.get() >= CLASSES as u32 / 2) {
            STATE.full.set_at(0, STATE.full.at(0).wrapping_add(1));
            break;
        }
        let mut entry = entry;
        if entry.vtable == 0 {
            entry.vtable = vtable;
            STATE.classes.set_at(h as usize, entry);
            STATE.class_count.bump();
        }
        if entry.vtable == vtable {
            entry.levels[level] = entry.levels[level].wrapping_add(1);
            STATE.classes.set_at(h as usize, entry);
            break;
        }
        n += 1;
        h = (h + 1) & (CLASSES as u32 - 1);
    }
}

/// One high-level component into the class-by-sector table.
fn count_pair(vtable: usize, sector: u32, level: usize) {
    let key = (vtable as u64).wrapping_mul(PAIR_KEY_FACTOR).wrapping_add(u64::from(sector));
    let mut h = hash(key, PAIRS as u32 - 1);
    let mut n = 0usize;
    loop {
        let entry = STATE.pairs.at(h as usize);
        if n == PAIRS || (entry.vtable == 0 && STATE.pair_count.get() >= PAIRS as u32 / 2) {
            STATE.full.set_at(2, STATE.full.at(2).wrapping_add(1));
            break;
        }
        let mut entry = entry;
        if entry.vtable == 0 {
            entry.vtable = vtable;
            entry.sector = sector;
            STATE.pairs.set_at(h as usize, entry);
            STATE.pair_count.bump();
        }
        if entry.vtable == vtable && entry.sector == sector {
            entry.levels[level - PAIR_FIRST_LEVEL] = entry.levels[level - PAIR_FIRST_LEVEL].wrapping_add(1);
            STATE.pairs.set_at(h as usize, entry);
            break;
        }
        n += 1;
        h = (h + 1) & (PAIRS as u32 - 1);
    }
}

/// One live component into the class, sector and pair tables.
fn visit(object: Address) {
    let Some(vtable) = object.read::<usize>() else {
        fault();
        return;
    };
    let Some(life) = object.offset(component::LIFECYCLE).read::<u8>() else {
        fault();
        return;
    };
    let Some(level) = object.offset(component::ATTENTION.offset).read::<u32>() else {
        fault();
        return;
    };
    if life == LIFECYCLE_DEAD {
        return;
    }
    let level = if level as usize >= LEVELS { 0 } else { level as usize };
    STATE.total.set(STATE.total.get().wrapping_add(1));
    STATE.levels.bump_at(level);
    count_class(vtable, level);
    let sector = sector_of(object, vtable);
    if sector != 0 {
        let mut entry = STATE.sectors.at(sector as usize - 1);
        entry.levels[level] = entry.levels[level].wrapping_add(1);
        STATE.sectors.set_at(sector as usize - 1, entry);
    }
    if level < PAIR_FIRST_LEVEL {
        return;
    }
    count_pair(vtable, sector, level);
}

/// The rows' order: classes by vtable.
fn class_order(a: &u32, b: &u32) -> i32 {
    let x = STATE.classes.at(*a as usize).vtable;
    let y = STATE.classes.at(*b as usize).vtable;
    i32::from(x > y) - i32::from(x < y)
}

/// The sector's runtime ID of a pair (0 without a sector).
fn pair_runtime(pair: &Pair) -> u64 {
    if pair.sector != 0 { STATE.sectors.at(pair.sector as usize - 1).runtime } else { 0 }
}

/// The rows' order: pairs by the sector's runtime ID, then vtable.
fn pair_order(a: &u32, b: &u32) -> i32 {
    let x = STATE.pairs.at(*a as usize);
    let y = STATE.pairs.at(*b as usize);
    let (rx, ry) = (pair_runtime(&x), pair_runtime(&y));
    if rx != ry {
        return if rx < ry { -1 } else { 1 };
    }
    i32::from(x.vtable > y.vtable) - i32::from(x.vtable < y.vtable)
}

/// Starts a count from nothing.
fn clear_tables() {
    STATE.classes.fill(NO_CLASS);
    STATE.sectors.fill(NO_SECTOR);
    STATE.pairs.fill(NO_PAIR);
    STATE.cache.fill(NO_ENTRY);
    STATE.levels.fill(0);
    STATE.class_count.set(0);
    STATE.sector_count.set(0);
    STATE.pair_count.set(0);
    STATE.total.set(0);
}

/// The registry object: the test's, or X4's through its global.
fn registry_object() -> Option<Address> {
    let own = STATE.registry.get();
    if !own.is_null() {
        return Some(own);
    }
    let found = image::read_global::<Address>(&universe_id::global::MAP);
    match found {
        Some(object) if !object.is_null() => Some(object),
        _ => {
            fault();
            None
        }
    }
}

/// Walks every block of the registry: the live slots of each bucket are visited. False: a read failed.
fn walk_registry(reg: Address) -> bool {
    for b in 0..BLOCK_COUNT {
        let Some(block) =
            reg.offset(component_registry::BLOCKS + size_of::<u64>() * b as usize).read::<Address>()
        else {
            fault();
            return false;
        };
        if block.is_null() {
            continue;
        }
        let slots = STATE.block_slots.get();
        let buckets = slots.div_ceil(ENTRIES_PER_BUCKET);
        for k in 0..buckets {
            let Some(bucket) =
                block.offset(k as usize * BUCKET_SIZE as usize).read::<[u8; BUCKET_SIZE as usize]>()
            else {
                fault();
                break;
            };
            let flags = u32::from_ne_bytes([
                bucket[BUCKET_FLAGS],
                bucket[BUCKET_FLAGS + 1],
                bucket[BUCKET_FLAGS + 2],
                bucket[BUCKET_FLAGS + 3],
            ]);
            // A bucket holds three slots; a slot is live when its flag bits 1 and 4 are set.
            let mut e = 0;
            while e < ENTRIES_PER_BUCKET && k * ENTRIES_PER_BUCKET + e < slots {
                if (flags >> (SLOT_FLAGS_FIRST_BIT + SLOT_FLAGS_WIDTH * e)) & SLOT_LIVE == SLOT_LIVE {
                    let at = BUCKET_OBJECT_BYTES * e as usize;
                    let mut word = [0u8; 8];
                    word.copy_from_slice(&bucket[at..at + 8]);
                    let object = Address::new(u64::from_ne_bytes(word) as usize);
                    if !object.is_null() {
                        visit(object);
                    }
                }
                e += 1;
            }
        }
    }
    true
}

/// Sorts the used class and pair entries for the rows.
fn sort_rows() {
    let mut classes = [0u32; CLASSES];
    let mut pairs = [0u32; PAIRS];
    let (mut nc, mut np) = (0usize, 0usize);
    for i in 0..CLASSES {
        if STATE.classes.at(i).vtable != 0 {
            classes[nc] = i as u32;
            nc += 1;
        }
    }
    for i in 0..PAIRS {
        if STATE.pairs.at(i).vtable != 0 {
            pairs[np] = i as u32;
            np += 1;
        }
    }
    crt::sort(&mut classes[..nc], class_order);
    crt::sort(&mut pairs[..np], pair_order);
    for (i, &entry) in classes[..nc].iter().enumerate() {
        STATE.rows_class.set_at(i, entry);
    }
    for (i, &entry) in pairs[..np].iter().enumerate() {
        STATE.rows_pair.set_at(i, entry);
    }
}

/// One count of the whole registry. False: not armed, or the registry cannot be read.
pub fn run(tick: u64) -> bool {
    if STATE.every.get() == 0 {
        return false;
    }
    let start = os::performance_counter();
    clear_tables();
    let Some(reg) = registry_object() else { return false };
    if !walk_registry(reg) {
        return false;
    }
    sort_rows();
    let end = os::performance_counter();
    let frequency = os::performance_frequency();
    STATE.micros.set(end.wrapping_sub(start).wrapping_mul(1_000_000).wrapping_div(frequency) as u64);
    STATE.tick.set(tick);
    STATE.runs.set(STATE.runs.get().wrapping_add(1));
    true
}
