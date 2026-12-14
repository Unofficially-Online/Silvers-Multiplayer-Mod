//! Waiting (bounded) until a model's front request is published by X4's calculator thread: the lock is
//! released between reads; the calculator's job is never run or cancelled here (C's spline_join_core,
//! spline_join_pending).
use x4::data::spline_calculator;
use x4::{Address, Ordering, image, net, thread};

use super::requests_read::front;
use super::state::{JoinCounters, STATE};
use super::types::{BEFORE, Front, PUBLISHED, Sample};

/// The calculator's worker is X4's and runs (its global, its vtable, its running byte 1).
fn calculator_runs() -> bool {
    let Some(worker) = image::address(spline_calculator::global::WORKER.rva).read::<Address>() else {
        return false;
    };
    if worker.is_null() {
        return false;
    }
    let vtable = image::address(spline_calculator::global::WORKER_VTABLE.rva);
    worker.read::<Address>() == Some(vtable)
        && worker.offset(spline_calculator::WORKER_RUNNING).read::<u8>() == Some(1)
}

/// What a wait found: whether the front is published or none is pending, the front as last read, and whether
/// it had to wait.
pub struct Joined {
    /// None pending, or the front published.
    pub ok: bool,
    /// The front as last read.
    pub front: Front,
    /// The front was unpublished at first.
    pub waited: bool,
}

/// Wait up to `timeout_ms` until `model`'s front request is published, counting in `counters`: not ok on an
/// unreadable deque, an unknown status, an unavailable calculator or a timeout (C's spline_join_core).
pub fn join(model: Address, timeout_ms: u32, counters: &JoinCounters) -> Joined {
    let (read, mut f) = front(model);
    let answer = |ok: bool, front: Front, waited: bool| Joined { ok, front, waited };
    if !read {
        return answer(false, f, false);
    }
    if f.count == 0 {
        return answer(true, f, false);
    }
    counters.joins.fetch_add(1, Ordering::SeqCst);
    if f.status > PUBLISHED {
        return answer(false, f, false);
    }
    if f.status == PUBLISHED {
        return answer(true, f, false);
    }
    if !calculator_runs() {
        return answer(false, f, false);
    }
    counters.waits.fetch_add(1, Ordering::SeqCst);
    let started = net::tick_count_ms();
    while f.status == 0 {
        if net::tick_count_ms().wrapping_sub(started) >= u64::from(timeout_ms) {
            counters.timeouts.fetch_add(1, Ordering::SeqCst);
            return answer(false, f, true);
        }
        thread::sleep(1);
        let (read, next) = front(model);
        f = next;
        if !read || f.count == 0 || f.status > PUBLISHED {
            return answer(false, f, true);
        }
    }
    answer(true, f, true)
}

/// A fixture update's wait, its front kept in the sample's before half (C's spline_join_pending).
pub fn join_pending(sample: &Sample, model: Address, timeout_ms: u32) -> bool {
    let joined = join(model, timeout_ms, &STATE.fixture);
    sample.waited.set(u64::from(joined.waited));
    sample.pending_count.set_at(BEFORE, joined.front.count);
    sample.pending_status.set_at(BEFORE, joined.front.status);
    sample.pending_flags.set_at(BEFORE, joined.front.flags);
    joined.ok
}
