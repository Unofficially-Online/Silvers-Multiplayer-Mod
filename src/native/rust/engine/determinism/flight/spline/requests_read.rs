//! A model's pending route request deque and its front request: how many are pending, and the front's status
//! and flags read under X4's result lock, as X4's update reads them (C's spline_front, spline_pending).
use x4::data::{spline_calculator, spline_flight_control_model, spline_request};
use x4::sync::X4Lock;
use x4::{Address, image};

use super::types::{DEQUE_MAP_MAX, DEQUE_WORDS, Front, Sample};

/// X4's lock the calculator publishes a request's status and flags under.
fn result_lock() -> X4Lock {
    X4Lock::at(image::address(spline_calculator::global::RESULT_LOCK.rva))
}

/// The front request of `queue` {proxy, map, map size (a power of two up to 4096), offset, count}: its block
/// from the map (two requests a block), then the request; None when the deque does not hold or a read fails.
fn front_request(queue: &[u64; DEQUE_WORDS]) -> Option<Address> {
    let (map, size, offset, count) = (queue[1], queue[2], queue[3], queue[4]);
    if map == 0 || size == 0 || size > DEQUE_MAP_MAX || size & (size - 1) != 0 || count > size * 2 {
        return None;
    }
    let block_at = map.wrapping_add(8 * ((offset >> 1) & (size - 1)));
    let block = Address::new(block_at as usize).read::<Address>().filter(|b| !b.is_null())?;
    block.offset(8 * (offset & 1) as usize).read::<Address>().filter(|r| !r.is_null())
}

/// The front of `model`'s pending deque (C's spline_front): false when the deque or the front request is
/// unreadable; `count` 0 (and true) when none is pending. Fields not reached stay zero, as C's zeroed record.
pub fn front(model: Address) -> (bool, Front) {
    let mut f = Front::default();
    let mut queue = [0u64; DEQUE_WORDS];
    if !model.offset(spline_flight_control_model::REQUESTS).read_slice(&mut queue) {
        return (false, f);
    }
    f.count = queue[4];
    if f.count == 0 {
        return (true, f);
    }
    let Some(request) = front_request(&queue) else {
        return (false, f);
    };
    f.front = request;
    // The calculator publishes status and flags under the lock X4's update reads them under.
    let lock = result_lock();
    lock.enter();
    let status = request.offset(spline_request::DONE).read::<u32>();
    if let Some(status) = status {
        f.status = status;
    }
    let flags = status.and_then(|_| request.offset(spline_request::proposed::FLAGS).read::<u32>());
    if let Some(flags) = flags {
        f.flags = flags;
    }
    lock.leave();
    (flags.is_some(), f)
}

/// The front of `model`'s deque into half `phase` of the sample (C's spline_pending): whether it was read.
pub fn pending(sample: &Sample, model: Address, phase: usize) -> bool {
    let (ok, f) = front(model);
    sample.pending_count.set_at(phase, f.count);
    sample.pending_status.set_at(phase, f.status);
    sample.pending_flags.set_at(phase, f.flags);
    ok
}
