//! The per-thread tallies: this thread's shard, an add, the one-in-16 timing.
use x4::Ordering;

use super::state::{SHARD_SLOT, STATE, TIMER};
use super::types::{SHARDS, Shard, TIMED_MASK};

/// This thread's shard; threads past the last shard share it with atomic adds.
pub fn shard_here() -> &'static Shard {
    if SHARD_SLOT.get() < 0 {
        let next = STATE.shard_next.fetch_add(1, Ordering::SeqCst);
        SHARD_SLOT.set(if next < SHARDS as i32 - 1 { next } else { SHARDS as i32 - 1 });
    }
    &STATE.shards[SHARD_SLOT.get() as usize]
}

/// Add `value` to one tally: a plain add in an owned shard, an interlocked add in the shared last one.
pub fn tally_add(shard: &Shard, path: usize, field: usize, value: u64) {
    let cell = &shard.v[path][field];
    if core::ptr::eq(shard, &STATE.shards[SHARDS - 1]) {
        cell.fetch_add(value, Ordering::SeqCst);
    } else {
        // C's plain `+=` by the shard's one writer (a load and a store, no lock).
        cell.store(cell.load(Ordering::Relaxed).wrapping_add(value), Ordering::Relaxed);
    }
}

/// Count one call of `path` in `field` on this thread's shard.
pub fn call_count(path: usize, field: usize) {
    tally_add(shard_here(), path, field, 1);
}

/// One call in 16 per thread is timed.
pub fn timed_count() -> bool {
    let timer = TIMER.get().wrapping_add(1);
    TIMER.set(timer);
    timer & TIMED_MASK == 0
}
