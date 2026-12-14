//! Completed octrees stay hidden until publication. The caller holds the octree lock.
use x4::Address;

use super::c_api as c;
use super::types::{Hidden, NOCT_HIDDEN, NOCT_INVALS};

/// Find an octree by its cache address, irrespective of the request key.
pub fn find(octree: Address) -> Option<usize> {
    (0..c::hidden_count.get() as usize).find(|&i| c::entry(&c::hidden, i).get().octree == octree)
}

/// Fill the hole from the end of the active range.
pub fn remove(index: usize) {
    let last = c::hidden_count.get() - 1;
    c::hidden_count.set(last);
    c::entry(&c::hidden, index).set(c::entry(&c::hidden, last as usize).get());
}

/// Also release an older result of the same request that the cache has already replaced.
pub fn show(octree: Address, key: u64) {
    for index in (0..c::hidden_count.get() as usize).rev() {
        let item = c::entry(&c::hidden, index).get();
        if item.octree == octree || item.key == key {
            remove(index);
        }
    }
}

/// Replace the old result before checking whether there is room for this one.
pub fn hide(octree: Address, due: u64, key: u64) -> bool {
    show(octree, key);
    let index = c::hidden_count.get();
    if index as usize >= NOCT_HIDDEN {
        c::fail(c"hidden_full");
        return false;
    }
    c::hidden_count.set(index + 1);
    c::entry(&c::hidden, index as usize).set(Hidden { octree, due, key });
    let size = u64::from(index + 1);
    if size > c::max_hidden.get() {
        c::max_hidden.set(size);
    }
    true
}

/// Walk backwards to the build's serial. If the ring lost part of that interval, assume stale.
pub fn invalidated(id: u64, serial: u64) -> bool {
    let count = c::inval_count();
    let capacity = NOCT_INVALS as u64;
    for offset in 0..count.min(capacity) {
        let index = (count - 1 - offset) % capacity;
        let event = c::entry(&c::invalidations_ring, index as usize).get();
        if event.serial <= serial {
            return false;
        }
        if event.id == id {
            return true;
        }
    }
    count > capacity
}
