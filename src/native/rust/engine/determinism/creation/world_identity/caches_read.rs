//! The per-thread caches of the sealed table: the busiest askers read a few hundred KB of their own instead
//! of the 64 MB table. A slab belongs to one thread; threads after the last slab ask the table. A write
//! (tests) turns the caches off until the next seal.
use x4::{Address, Ordering};

use super::state::{COUNT, EPOCH, SLAB_HERE, STATE, TABLE};
use super::types::{CACHE_SLABS, CacheSlab, CacheTable, Entry};

/// SLAB_HERE: this thread has not taken a slab yet.
const SLAB_UNTAKEN: i32 = -1;
/// SLAB_HERE: every slab was taken by another thread.
const SLAB_NONE: i32 = -2;

/// The table's address as the slabs and the reverse index remember it (0: none).
pub fn table_address() -> Address {
    TABLE.get().map_or(Address::new(0), |table| Address::new(table.as_ptr() as usize))
}

/// The calling thread's slab and its entries, valid for the table as it is now; None while the caches are
/// off, for a thread without a slab, and when its entries cannot be allocated (C's world_id_cache_here).
pub fn cache_here() -> Option<(&'static CacheSlab, CacheTable)> {
    let mut s = SLAB_HERE.get();
    if s == SLAB_UNTAKEN {
        let next = STATE.slab_next.fetch_add(1, Ordering::SeqCst);
        s = if next < CACHE_SLABS as i32 { next } else { SLAB_NONE };
        SLAB_HERE.set(s);
    }
    if s < 0 {
        return None;
    }
    let slab = &STATE.slabs[s as usize];
    let epoch = EPOCH.load(Ordering::SeqCst);
    let count = COUNT.load(Ordering::SeqCst);
    if epoch == 0 {
        return None;
    }
    let table = table_address();
    if slab.epoch.get() != epoch || slab.table.get() != table || slab.count.get() != count {
        if slab.entries.get().is_none() {
            slab.entries.set(CacheTable::allocate());
            crate::diagnostics::mem_count::buffer(&slab.entries);
        }
        let entries = slab.entries.get()?;
        entries.with_mut(|all| all.fill(Entry::default()));
        STATE.memo[s as usize].invalidate();
        slab.epoch.set(epoch);
        slab.table.set(table);
        slab.count.set(count);
    }
    slab.entries.get().map(|entries| (slab, entries))
}

/// Cache hits, misses and slabs in use over every slab, for status rows; each slab's counters are read
/// without a lock (C's world_id_cache_counts).
pub fn cache_counts() -> (u64, u64, u32) {
    let mut hits = 0u64;
    let mut misses = 0u64;
    let mut slabs = 0u32;
    for slab in &STATE.slabs {
        if slab.entries.get().is_some() {
            hits = hits.wrapping_add(slab.hits.get());
            misses = misses.wrapping_add(slab.misses.get());
            slabs += 1;
        }
    }
    (hits, misses, slabs)
}
