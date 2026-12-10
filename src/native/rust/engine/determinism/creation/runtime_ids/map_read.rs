//! X4's ID map read as X4's code reads it (plain loads, no guard): the map, a slot's bucket, link word, used bit
//! and generation, the counters, the next ID.
use x4::Address;
use x4::data::{id_registry, universe_id, universe_id_map_bucket};

use super::types::{BLOCK_COUNT, BLOCK_SHIFT, Counts, GENERATION_MASK, GENERATION_SHIFT};

/// Slots per bucket.
const BUCKET_SLOTS: u32 = 3;
/// A slot's link word: prev (low 32 bits) | next << 32.
const LINK_BYTES: u32 = 8;
/// The low bits of a slot's index inside its block.
const BLOCK_INDEX_MASK: u32 = (1 << BLOCK_SHIFT) - 1;
/// The used bit of entry e sits at bit e * USED_STRIDE + USED_FIRST of the bucket's flags.
const USED_STRIDE: u32 = 4;
/// The used bit of entry 0.
const USED_FIRST: u32 = universe_id_map_bucket::proposed::FLAGS_FIRST_BIT;
/// The bits of one generation in the bucket's generation words.
const GENERATION_BITS: u32 = 16;

/// The map (a plain load of X4's global pointer); null before X4 made it.
pub fn map() -> Address {
    x4::image::load_global(&universe_id::global::MAP)
}

/// The bucket of a 1-based slot and its entry in it; None when the slot's block does not exist.
pub fn bucket(map: Address, slot: u32) -> Option<(Address, u32)> {
    if slot == 0 {
        return None;
    }
    let index = slot - 1;
    let block = index >> BLOCK_SHIFT;
    if block >= BLOCK_COUNT {
        return None;
    }
    let base = map.offset(id_registry::proposed::BANKS + block as usize * 8).load_plain::<Address>();
    if base.is_null() {
        return None;
    }
    let low = index & BLOCK_INDEX_MASK;
    let at = u64::from(low / BUCKET_SLOTS) * u64::from(id_registry::proposed::GROUP_SIZE);
    Some((base.offset(at as usize), low % BUCKET_SLOTS))
}

/// The link word of a slot; None when its block does not exist.
pub fn slot(map: Address, slot: u32) -> Option<Address> {
    bucket(map, slot).map(|(bucket, entry)| bucket.offset((entry * LINK_BYTES) as usize))
}

/// The slot's next slot (the link word's high half).
pub fn next_of(word: u64) -> u32 {
    (word >> 32) as u32
}

/// The slot's previous slot (the link word's low half).
pub fn prev_of(word: u64) -> u32 {
    word as u32
}

/// Whether the slot is in use; a slot without a block counts as used.
pub fn slot_used(map: Address, slot: u32) -> bool {
    match bucket(map, slot) {
        None => true,
        Some((bucket, entry)) => {
            let flags = bucket.offset(id_registry::proposed::GROUP_FLAGS).load_plain::<u32>();
            (flags >> (entry * USED_STRIDE + USED_FIRST)) & 1 != 0
        }
    }
}

/// The slot's 16-bit generation; u32::MAX when its block does not exist.
pub fn slot_generation(map: Address, slot: u32) -> u32 {
    let Some((bucket, entry)) = bucket(map, slot) else {
        return u32::MAX;
    };
    let word = bucket
        .offset(id_registry::proposed::GROUP_GENERATIONS + (entry >> 1) as usize * 4)
        .load_plain::<u32>();
    (word >> ((entry & 1) * GENERATION_BITS)) & GENERATION_MASK
}

/// The map's counters, in C's read order.
pub fn counts(map: Address) -> Counts {
    let inserts = map.offset(id_registry::proposed::INSERTS).load_plain::<u64>();
    let live = map.offset(id_registry::proposed::LIVE).load_plain::<u32>();
    let free = map.offset(id_registry::proposed::FREE).load_plain::<u32>();
    let generation = map.offset(id_registry::proposed::HIGHEST_GENERATION).load_plain::<u32>();
    let head = map.offset(id_registry::proposed::HEAD).load_plain::<u32>();
    let tail = map.offset(id_registry::proposed::TAIL).load_plain::<u32>();
    Counts { inserts, live, free, head, tail, generation, pad: 0 }
}

/// The ID the next allocation gets (under X4's map lock; AssignNewID unless a new block is due first).
pub fn next(map: Address) -> u64 {
    let head = map.offset(id_registry::proposed::HEAD).load_plain::<u32>();
    if head == 0 {
        return 0;
    }
    (u64::from(slot_generation(map, head) & GENERATION_MASK) << GENERATION_SHIFT) | u64::from(head)
}

/// One of the map's u32 fields (HEAD, TAIL, FREE).
pub fn field(map: Address, offset: usize) -> u32 {
    map.offset(offset).load_plain::<u32>()
}

/// Write one of the map's u32 fields.
pub fn set_field(map: Address, offset: usize, value: u32) {
    map.offset(offset).store_plain::<u32>(value);
}

/// X4's critical section of the map.
pub fn lock(map: Address) -> x4::sync::X4Lock {
    x4::sync::X4Lock::at(map.offset(id_registry::proposed::LOCK))
}
