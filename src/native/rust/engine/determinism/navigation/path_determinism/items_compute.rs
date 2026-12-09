//! The stamping order: the admitted members as items, sorted by class then key by an LSD radix sort, reused
//! while the walk is unchanged (C: path_det_elapsed_us, path_det_item_order, path_det_sort_items,
//! path_det_collect).
use x4::Address;

use super::batches_read::{Walked, walk};
use super::c_api;
use super::controllers_find::set_publish;
use super::state::{STATE, TABLES};
use super::types::{Class, Item};

/// Byte passes of the radix sort: the key's eight bytes, then the class.
const PASSES: usize = 9;
/// Values of one byte.
const BYTE_VALUES: usize = 256;

/// Microseconds between two performance-counter readings (0 when the clock went back or has no frequency).
pub fn elapsed_us(from: i64, to: i64) -> u64 {
    let f = x4::os::performance_frequency();
    if f != 0 && to >= from { (to.wrapping_sub(from).wrapping_mul(1_000_000) / f) as u64 } else { 0 }
}

/// The reference order (tests, through qsort): by class, then key.
pub fn item_order(p: &Item, q: &Item) -> i32 {
    if p.klass != q.klass {
        return if p.klass < q.klass { -1 } else { 1 };
    }
    if p.id < q.id { -1 } else { i32::from(p.id > q.id) }
}

/// Byte `pass` of an item: the key's bytes from the lowest, then the class's low byte.
fn radix_byte(item: &Item, pass: usize) -> usize {
    if pass < 8 {
        ((item.id >> (8 * pass)) & u64::from(u8::MAX)) as usize
    } else {
        (item.klass.value() & u32::from(u8::MAX)) as usize
    }
}

/// Sort the first `n` items by class, then key (stable; passes whose bytes are all equal are skipped).
pub fn sort_items(items: &mut [Item], n: usize) {
    TABLES.counts.with_mut(|counts| {
        let counts: &mut [[u32; BYTE_VALUES]] = counts;
        for row in counts.iter_mut() {
            row.fill(0);
        }
        for item in &items[..n] {
            for (pass, row) in counts.iter_mut().enumerate() {
                row[radix_byte(item, pass)] += 1;
            }
        }
        TABLES.sort_tmp.with_mut(|tmp| {
            let mut in_items = true;
            for (pass, row) in counts.iter().enumerate().take(PASSES) {
                let used = row.iter().filter(|&&c| c != 0).count();
                if used <= 1 {
                    continue; // every item has the same byte here: the pass would keep the order
                }
                let mut at = [0u32; BYTE_VALUES];
                let mut sum = 0u32;
                for v in 0..BYTE_VALUES {
                    at[v] = sum;
                    sum = sum.wrapping_add(row[v]);
                }
                let (from, to): (&mut [Item], &mut [Item]) =
                    if in_items { (&mut *items, &mut *tmp) } else { (&mut *tmp, &mut *items) };
                for item in &from[..n] {
                    let v = radix_byte(item, pass);
                    to[at[v] as usize] = *item;
                    at[v] += 1;
                }
                in_items = !in_items;
            }
            if !in_items {
                items[..n].copy_from_slice(&tmp[..n]);
            }
        });
    });
}

/// The stamping order of this walk: rebuilt and sorted only when the walk differs from the previous one.
/// 0: the walk failed; 1: done; 2: a duplicate key (fails the frame).
pub fn collect(manager: Address, nav_vtable: Address, count: &mut u32, skipped: &mut u64) -> i32 {
    let mut walked = Walked::default();
    *count = 0;
    STATE.timings.sort_us.set(0);
    let ok = walk(manager, nav_vtable, &mut walked);
    *skipped = walked.skipped;
    if !ok {
        STATE.order.valid.set(false);
        return 0;
    }
    // Runtime IDs are process-local; order by the portable saved ID.
    STATE.keys.unmapped.set(STATE.keys.unmapped.get().wrapping_add(walked.unmapped));
    STATE.keys.created.set(STATE.keys.created.get().wrapping_add(walked.created));
    if walked.same && STATE.order.valid.is_set() {
        *count = STATE.order.count.get();
        STATE.order.reuses.bump();
        return 1;
    }
    let sort_start = x4::os::performance_counter();
    let mut n = 0usize;
    for k in 0..STATE.walk.members.get() as usize {
        let e = TABLES.seq.at(k);
        if e.admitted == 0 {
            continue;
        }
        let item = if u32::from(e.klass) == c_api::KEY_CREATED {
            Item { id: e.saved, controller: e.controller, klass: Class::CREATED, pad: [0; 4] }
        } else {
            let id = if e.saved != 0 { e.saved } else { (1u64 << 63) | e.runtime };
            Item {
                id,
                controller: e.controller,
                klass: if id >> 63 != 0 { Class::LOCAL } else { Class::SAVED },
                pad: [0; 4],
            }
        };
        TABLES.items.set_at(n, item);
        n += 1;
    }
    TABLES.items.with_mut(|items| sort_items(items, n));
    STATE.order.valid.set(false);
    STATE.order.count.set(n as u32);
    *count = n as u32;
    STATE.order.rebuilds.bump();
    for i in 1..n {
        let (a, b) = (TABLES.items.at(i), TABLES.items.at(i - 1));
        if a.id == b.id && a.klass == b.klass {
            STATE.walk.valid.set(false);
            return 2;
        }
    }
    let sort_end = x4::os::performance_counter();
    STATE.timings.sort_us.set(elapsed_us(sort_start, sort_end));
    if STATE.switches.set_on.load(x4::Ordering::Relaxed) != 0 {
        TABLES.items.with_mut(|items| set_publish(items, n));
    }
    STATE.order.valid.set(true);
    1
}
