//! Total time and longest job in each of the two queues.
use x4::{AtomicI64, Ordering};

use super::state::STATE;

/// `us` above the maximum at `max` becomes it (C's plain volatile compare and store).
fn raise(max: &AtomicI64, us: i64) {
    if us > max.load(Ordering::SeqCst) {
        max.store(us, Ordering::SeqCst);
    }
}

/// Only the calculator thread updates the totals.
pub fn count_job(steer: i32, us: i64) {
    let us = us.max(0);
    let d = &STATE.drain;
    let (total_max, total_sum) =
        if steer != 0 { (&d.steer_us_max, &d.steer_us_sum) } else { (&d.route_us_max, &d.route_us_sum) };
    raise(total_max, us);
    total_sum.fetch_add(us, Ordering::SeqCst);
}
