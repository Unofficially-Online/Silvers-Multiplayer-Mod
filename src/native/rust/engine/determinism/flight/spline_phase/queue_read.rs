//! Both calculator queues' counts, each read under X4's own lock (C: scw_queue_count).
use x4::sync::X4Lock;

use super::state::STATE;

/// The route and steering jobs still counted (each count drops only after its job is published); None when a
/// queue is not set or a count is unreadable.
pub fn read_queued() -> Option<u64> {
    let places = STATE.queues.get();
    let (route_lock, route_at) = (places.route_lock, places.route_count);
    let (steer_lock, steer_at) = (places.steer_lock, places.steer_count);
    if route_lock.is_null() || route_at.is_null() || steer_lock.is_null() || steer_at.is_null() {
        return None;
    }
    let routes = X4Lock::at(route_lock).plain(|| route_at.read::<u64>());
    // C takes the steering lock even when the route count failed; it reads that count only when the first was read
    let jobs = X4Lock::at(steer_lock).plain(|| if routes.is_some() { steer_at.read::<u64>() } else { None });
    let total = routes.unwrap_or(0).wrapping_add(jobs.unwrap_or(0));
    if routes.is_some() && jobs.is_some() { Some(total) } else { None }
}
