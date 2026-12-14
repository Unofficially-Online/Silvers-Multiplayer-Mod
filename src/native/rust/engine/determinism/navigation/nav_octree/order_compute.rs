//! Assign newly opened records in portable order at the join, under the octree lock.
use x4::c::Word;
use x4::crt;

use super::state::STATE;
use super::types::{BUILT, Fresh, KEY_NONE, NOCT_ORDER, NOOP, Order, Record, VISIBLE};
use super::{c_api as c, records_apply, visibility_apply};

/// An index addresses one position in the shared assignment ring.
pub fn at(index: u64) -> Word<Order> {
    c::entry(&c::order, index as usize & (NOCT_ORDER - 1))
}

/// A missing record or one replaced by a later generation no longer blocks the report.
pub fn done(index: u64) -> bool {
    let item = at(index).get();
    let Some(place) = records_apply::find(item.key) else {
        return true;
    };
    let record = place.get();
    record.generation != item.generation || matches!(record.state, BUILT | NOOP | VISIBLE)
}

/// Show a request without portable identity immediately, dropping hidden results by key alone.
fn show_local(place: Word<Record>) {
    let mut record = place.get();
    record.state = VISIBLE;
    place.set(record);
    c::live.set(c::live.get().wrapping_sub(1));
    c::add_local_records();
    for i in (0..c::hidden_count.get() as usize).rev() {
        if c::entry(&c::hidden, i).get().key == record.key {
            visibility_apply::remove(i);
        }
    }
}

/// Keep each live unassigned key once. The identity lookup does not borrow the sort buffer.
fn collect() -> usize {
    let mut count = 0;
    for i in 0..c::fresh_count.get() as usize {
        let key = c::entry(&c::fresh, i).get();
        let Some(place) = records_apply::find(key) else {
            continue;
        };
        let record = place.get();
        if record.index != 0 || !record.live() || (0..count).any(|j| STATE.fresh.at(j).key == record.key) {
            continue;
        }
        let mut class = KEY_NONE;
        let portable = c::world_key(record.key >> 1, &mut class);
        if class == KEY_NONE {
            show_local(place);
            continue;
        }
        let current = place.get();
        let item = Fresh { key: current.key, portable, generation: current.generation, class };
        STATE.fresh.set_at(count, item);
        count += 1;
    }
    c::fresh_count.set(0);
    count
}

/// The request flag breaks ties between the two sets for the same portable object.
fn compare(a: &Fresh, b: &Fresh) -> i32 {
    (a.class, a.portable, a.key & 1).cmp(&(b.class, b.portable, b.key & 1)) as i32
}

/// Extend the agreement receipt's FNV-1a hash by all eight bytes of each word.
pub fn keys_fold(mut hash: u64, class: u32, portable: u64, flag: u64, tick: u64) -> u64 {
    for word in [u64::from(class), portable, flag, tick] {
        for byte in word.to_le_bytes() {
            hash = (hash ^ u64::from(byte)).wrapping_mul(1_099_511_628_211);
        }
    }
    hash
}

/// Assign successive indices, retaining earlier assignments if the publication ring fills.
pub fn assign(tick: u64) -> bool {
    let count = collect();
    STATE.fresh.with_mut(|items| crt::sort(&mut items[..count], compare));
    for i in 0..count {
        let index = c::next_index.get();
        if index.wrapping_sub(c::shown_index()) >= NOCT_ORDER as u64 {
            c::fail(c"order_full");
            return false;
        }
        let item = STATE.fresh.at(i);
        let place = records_apply::find(item.key).expect("live request under octree lock");
        let mut record = place.get();
        record.index = index.wrapping_add(1);
        place.set(record);
        at(index).set(Order {
            key: item.key,
            generation: item.generation,
            assigned: tick,
            agreed: 0,
            shown: 0,
            pad: [0; 6],
        });
        let hash = keys_fold(c::keys_hash.get(), item.class, item.portable, item.key & 1, tick);
        c::keys_hash.set(hash);
        c::next_index.set(index.wrapping_add(1));
    }
    true
}

/// A display-only request 171 ticks early must still differ after the next identical assignment.
#[test]
fn assignment_tick_stays_in_receipt() {
    let start = 14_695_981_039_346_656_037;
    let early = keys_fold(start, 1, 457482, 0, 40420);
    let later = keys_fold(start, 1, 457482, 0, 40591);
    assert_eq!(early, 15_203_654_842_294_787_170);
    assert_ne!(early, later);
    assert_ne!(keys_fold(early, 1, 457982, 0, 40591), keys_fold(later, 1, 457982, 0, 40591));
}
