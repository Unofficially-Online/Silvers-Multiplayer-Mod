//! The keys' caches. Pointer vectors (sub-cue slots, created lists) are read once per capture or admission; root
//! keys once per root and static cue keys once per static cue, cached by address (open addressing, linear probe;
//! a full cache computes again). join_keys_reset forgets them all at each capture and admission.
use x4::crt::CBlock;
use x4::global::Cell;
use x4::lockstep::mix;
use x4::{Address, data::cue};

use super::c_api::{reader, vector_items_read};
use super::state::STATE;
use super::types::{KeyCache, ROOTS, VECS, VecCache};

/// Our bound on a pointer vector's items (C's JOIN_CUE_LIST_MAX): a longer one is not read.
pub const LIST_MAX: u64 = 1_000_000;

/// A vector's index answer when the item is not in it.
pub const INDEX_ABSENT: i64 = -1;

/// A vector's index answer when the vector cannot be read.
pub const INDEX_UNREADABLE: i64 = -2;

/// Which key cache (C hands join_roots or join_statics over).
#[derive(Clone, Copy)]
pub enum Cache {
    /// Root instances' keys.
    Roots,
    /// Static cues' path keys.
    Statics,
}

/// The cache's table.
fn table_of(cache: Cache) -> &'static Cell<[KeyCache; ROOTS]> {
    match cache {
        Cache::Roots => &STATE.roots,
        Cache::Statics => &STATE.statics,
    }
}

/// The first slot `at` probes (C's lockstep_mix(at) % JOIN_ROOTS).
fn first_slot(at: usize) -> usize {
    (mix(at as u64) % ROOTS as u64) as usize
}

/// C's join_cache_get: the key cached for `at` (a free slot on the way: none; 0 asks for a free slot's key).
pub fn cache_get(cache: Cache, at: usize) -> Option<u64> {
    let table = table_of(cache);
    let mut i = first_slot(at);
    for _ in 0..ROOTS {
        let slot = table.at(i);
        if slot.at == at {
            return Some(slot.key);
        }
        if slot.at == 0 {
            return None;
        }
        i = (i + 1) % ROOTS;
    }
    None
}

/// C's join_cache_put: `key` into the first free slot from `at`'s (a full cache keeps nothing).
pub fn cache_put(cache: Cache, at: usize, key: u64) {
    let table = table_of(cache);
    let mut i = first_slot(at);
    for _ in 0..ROOTS {
        if table.at(i).at == 0 {
            table.set_at(i, KeyCache { at, key });
            return;
        }
        i = (i + 1) % ROOTS;
    }
}

/// C's join_keys_reset: every cached vector freed, every cache slot free.
pub fn keys_reset() {
    for i in 0..VECS {
        if let Some(items) = STATE.vecs.at(i).items {
            items.free();
        }
    }
    STATE.vecs.fill(VecCache::EMPTY);
    STATE.vecs_next.set(0);
    STATE.roots.fill(KeyCache::default());
    STATE.statics.fill(KeyCache::default());
}

/// C's join_vector: the vector at `at` ({begin, end} of pointers), from the cache or read into it (the oldest
/// slot replaced); None for 0, an unreadable or malformed vector, more than LIST_MAX items, or no memory.
fn vector(at: usize) -> Option<VecCache> {
    for i in 0..VECS {
        let cached = STATE.vecs.at(i);
        if at != 0 && cached.at == at {
            return Some(cached);
        }
    }
    if at == 0 {
        return None;
    }
    let read = reader();
    let begin = read.read::<usize>(Address::new(at))?;
    let end = read.read::<usize>(Address::new(at).offset(8))?;
    if end < begin || (end - begin) % 8 != 0 || ((end - begin) / 8) as u64 > LIST_MAX {
        return None;
    }
    let n = ((end - begin) / 8) as u32;
    let items = if n != 0 { CBlock::<usize>::allocate(n as usize) } else { None };
    if n != 0 {
        let whole = match items {
            Some(block) => vector_items_read(begin, block, n.wrapping_mul(8)),
            None => false,
        };
        if !whole {
            if let Some(block) = items {
                block.free();
            }
            return None;
        }
    }
    let next = STATE.vecs_next.get();
    STATE.vecs_next.set(next.wrapping_add(1));
    let slot = next as usize % VECS;
    if let Some(old) = STATE.vecs.at(slot).items {
        old.free();
    }
    let cached = VecCache { at, items, n };
    STATE.vecs.set_at(slot, cached);
    Some(cached)
}

/// C's join_vector_index: `item`'s position in the vector at `at` (every slot, or with `dense` the non-empty ones
/// before it, as the save writes a created list) and its length; INDEX_ABSENT, or INDEX_UNREADABLE with length 0.
pub fn vector_index(at: usize, item: usize, dense: bool) -> (i64, u32) {
    let Some(v) = vector(at) else {
        return (INDEX_UNREADABLE, 0);
    };
    let mut seen: i64 = 0;
    for i in 0..v.n {
        let there = v.items.expect("join_vector items").at(i as usize);
        if there == item {
            return (if dense { seen } else { i64::from(i) }, v.n);
        }
        if there != 0 {
            seen += 1;
        }
    }
    (INDEX_ABSENT, v.n)
}

/// The sub-cue slots of a cue (its vector's address: C's parent + JOIN_CUE_CHILDREN).
pub fn sub_cues_of(parent: usize) -> usize {
    parent.wrapping_add(cue::SUB_CUES)
}

/// The root instances a cue created (C's creator + JOIN_CUE_INSTANCES).
pub fn created_of(creator: usize) -> usize {
    creator.wrapping_add(cue::CREATED_INSTANCES)
}

/// C's join_append: `text` appended to a row text at `used` with ' ' and '|' as '_', truncated to the buffer
/// (always 0-terminated when it has room); the new length.
pub fn append(out: &mut [u8], used: usize, text: &[u8]) -> usize {
    let capacity = out.len();
    let mut used = used;
    for &byte in text {
        if used + 1 >= capacity {
            break;
        }
        out[used] = if byte == b' ' || byte == b'|' { b'_' } else { byte };
        used += 1;
    }
    if capacity != 0 {
        out[if used < capacity { used } else { capacity - 1 }] = 0;
    }
    used
}
