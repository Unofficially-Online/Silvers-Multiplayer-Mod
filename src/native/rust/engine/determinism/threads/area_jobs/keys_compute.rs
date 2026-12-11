//! A job's key: the tick and the job's place in it (the request's, inline or deferred alike) (C's
//! areaj_next_key). Simulation thread.
use x4::Ordering;

use super::c_api;
use super::state::STATE;
use super::types::DOMAIN;

/// The next request's key and its place in the tick (C's areaj_next_key; its stats.issued reads in C's order).
pub fn key_compute() -> (u64, u32) {
    if c_api::issued_tick() != STATE.tick.get() {
        STATE.tick.set(c_api::issued_tick());
        STATE.ordinal.swap(0, Ordering::SeqCst);
    }
    let ordinal = STATE.ordinal.fetch_add(1, Ordering::SeqCst).wrapping_add(1) as u32;
    let key = c_api::lockstep_seed(DOMAIN, c_api::issued_tick(), u64::from(ordinal), 0, 0, 0);
    (key, ordinal)
}
