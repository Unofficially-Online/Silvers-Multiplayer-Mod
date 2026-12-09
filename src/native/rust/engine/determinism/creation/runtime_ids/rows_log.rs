//! Shared allocations per tick (native_gate_runtime_ids_rows, diagnostic, set mode): every shared allocation after
//! the seal adds its caller key to the open row; the gate boundary closes it into a ring with the tick and next ID.
use x4::Ordering;

use super::c_api;
use super::state::STATE;
use super::types::{ROUTE_SHARED, ROW_ENDS, ROW_KEYS, ROW_RING, SLOT_MASK, TickRow};

/// One shared allocation into the row (under the callers' lock; C's rid_row_add).
fn row_add(r: &TickRow, key: u32, thread: u32, slot: u32) {
    if r.count.get() == 0 {
        r.first.set(slot);
    }
    r.last.set(slot);
    r.count.set(r.count.get().wrapping_add(1));
    let class = thread.min(2) as usize;
    r.threads.set_at(class, r.threads.at(class).wrapping_add(1));
    let count = r.count.get();
    if count as usize <= ROW_ENDS {
        r.head.set_at(count as usize - 1, key);
    }
    r.tail.set_at((count.wrapping_sub(1) as usize) % ROW_ENDS, key);
    r.seq.set(c_api::lockstep_mix(r.seq.get() ^ u64::from(key)));
    r.sum.set(r.sum.get().wrapping_add(c_api::lockstep_mix(u64::from(key))));
    for i in 0..r.keys.get() as usize {
        if r.key.at(i) == key {
            r.key_count.set_at(i, r.key_count.at(i).wrapping_add(1));
            return;
        }
    }
    let keys = r.keys.get() as usize;
    if keys < ROW_KEYS {
        r.key.set_at(keys, key);
        r.key_count.set_at(keys, 1);
        r.keys.set(r.keys.get() + 1);
    } else {
        r.other.set(r.other.get().wrapping_add(1));
    }
}

/// A shared allocation after the seal into the open row (C's rid_row_note).
pub fn row_note(hash: u64, thread: u32, route: u32, id: u64) {
    if STATE.rows_on.get() == 0 || STATE.sealed.get() == 0 || route != ROUTE_SHARED {
        return;
    }
    STATE
        .callers_lock
        .with_exclusive(|| row_add(&STATE.row_open, hash as u32, thread, id as u32 & SLOT_MASK));
}

/// At the gate boundary: the open row, if any, goes to the ring with the tick and the next ID, its keys sorted
/// (C's rid_row_close).
pub fn row_close(tick: u64, next: u64) {
    if STATE.rows_on.get() == 0 {
        return;
    }
    let r = TickRow::new();
    STATE.callers_lock.with_exclusive(|| {
        r.copy_from(&STATE.row_open);
        STATE.row_open.clear();
    });
    if r.count.get() == 0 {
        return;
    }
    r.tick.set(tick);
    r.next.set(next);
    let mut key = r.key.get();
    let mut key_count = r.key_count.get();
    for i in 1..r.keys.get() as usize {
        let mut j = i;
        while j > 0 && key[j - 1] > key[j] {
            key.swap(j, j - 1);
            key_count.swap(j, j - 1);
            j -= 1;
        }
    }
    r.key.set(key);
    r.key_count.set(key_count);
    let index = STATE.rows.fetch_add(1, Ordering::SeqCst);
    STATE.row_ring[(index as u64 % ROW_RING as u64) as usize].copy_from(&r);
}
