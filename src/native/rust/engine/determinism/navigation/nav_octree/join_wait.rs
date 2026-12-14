//! The first join waits for visible records which the joiner still has to build.
use x4::{Address, os, thread};

use super::c_api::{self as c, Array};
use super::types::{JoinKey, NOCT_JOIN_WAITS, NOCT_RECORDS, VISIBLE};
use super::{snapshots_capture, visibility_apply};

/// Keep the oldest keys when the admission exceeds the wait list's capacity.
pub fn queue(key: u64) {
    let next = c::wait_count.get();
    if (next as usize) < NOCT_JOIN_WAITS {
        c::wait_count.set(next + 1);
        c::entry(&c::waits, next as usize).set(key);
    }
}

/// Publish the hold and initial remaining count after either stage of adoption.
pub fn publish() {
    c::set_hold(i32::from(c::wait_count.get() > 0));
    c::set_wait_left(u64::from(c::wait_count.get()));
}

/// Keep hidden keys hidden. The joiner's other unassigned records may show as soon as built.
pub fn native(hidden: Array<JoinKey>) {
    c::wait_count.set(0);
    c::reset_native();
    c::set_wait_left(0);
    for index in 0..NOCT_RECORDS {
        let slot = c::entry(&c::records, index);
        let mut record = slot.get();
        if !record.live() || record.index != 0 {
            continue;
        }
        if (0..hidden.count()).any(|i| {
            let item = hidden.get(i);
            item.id != 0 && item.key() == record.key
        }) {
            continue;
        }
        visibility_apply::show(record.octree, record.key);
        if record.octree.is_null() {
            queue(record.key);
        }
        record.state = VISIBLE;
        record.octree = Address::NULL;
        slot.set(record);
        c::live.set(c::live.get().wrapping_sub(1));
        c::add_native();
    }
    publish();
}

/// Discard a gone object or publish a result, balancing both references in the cache's order.
fn ready(cache: Address, get: c::Get, key: u64) -> bool {
    let object = if c::test_get().is_null() { c::object_for(key >> 1) } else { Address::new(key as usize) };
    if object.is_null() {
        return true;
    }
    let octree = c::lookup_cached(get, cache, object, (key & 1) as u32);
    if c::test_get().is_null() {
        snapshots_capture::release(object);
    }
    if octree.is_null() {
        return false;
    }
    c::locked(|| visibility_apply::show(octree, key));
    octree.decrement_i32();
    true
}

/// Check every outstanding key once before testing the deadline, including on a zero budget.
pub fn wait(cache: Address, tick: u64) {
    let get = c::wait_get();
    let start = os::tick_count64();
    loop {
        let mut left = 0;
        for i in 0..c::wait_count.get() as usize {
            let slot = c::entry(&c::waits, i);
            let key = slot.get();
            if key == 0 {
                continue;
            }
            if ready(cache, get, key) {
                slot.set(0);
            } else {
                left += 1;
            }
        }
        c::set_wait_left(left);
        if left == 0 || os::tick_count64().wrapping_sub(start) >= u64::from(c::hold_ms()) {
            break;
        }
        thread::sleep(20);
        snapshots_capture::capture(tick);
    }
    c::set_waited_ms(os::tick_count64().wrapping_sub(start));
}
