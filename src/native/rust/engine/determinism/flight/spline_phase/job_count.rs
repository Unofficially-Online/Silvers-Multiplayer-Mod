//! A job's time and key counted after X4's job ran, on the calculator thread: the drain's counts, sums, maxima and
//! hash, and the sums and maxima since arming (C: scw_job_done).
use x4::{AtomicI64, Ordering};

use super::key_compute::fnv;
use super::state::STATE;

/// `us` above the maximum at `max` becomes it (C's plain volatile compare and store).
fn raise(max: &AtomicI64, us: i64) {
    if us > max.load(Ordering::SeqCst) {
        max.store(us, Ordering::SeqCst);
    }
}

/// One job done: a steering job when `steer` is not 0, else a route (its low byte is hashed as C's kind);
/// `us` below 0 counts as 0.
pub fn count_job(steer: i32, key: u64, us: i64) {
    let us = us.max(0);
    let d = &STATE.drain;
    let (n, sum, drain_max, total_max, total_sum) = if steer != 0 {
        (&d.steer_n, &d.steer_us, &d.steer_max, &d.steer_us_max, &d.steer_us_sum)
    } else {
        (&d.route_n, &d.route_us, &d.route_max, &d.route_us_max, &d.route_us_sum)
    };
    n.fetch_add(1, Ordering::SeqCst);
    sum.fetch_add(us, Ordering::SeqCst);
    raise(drain_max, us);
    raise(total_max, us);
    total_sum.fetch_add(us, Ordering::SeqCst);
    let kind = [steer as u8];
    d.xh.set(fnv(fnv(d.xh.get(), &kind), &key.to_le_bytes()));
}
