//! Convert signed performance counts to microseconds in the same integer order as the gate.
use x4::{Cell, os};

use super::state::STATE;

/// Query again on the next call if the frequency was zero.
fn frequency(cache: &Cell<i64>) -> i64 {
    if cache.get() == 0 {
        cache.set(os::performance_frequency());
    }
    cache.get()
}

/// Elapsed time between two counter readings, including C's unsigned result for a reversed interval.
pub fn elapsed(begin: i64, end: i64) -> u64 {
    let rate = frequency(&STATE.interval_frequency);
    if rate == 0 {
        return 0;
    }
    (end.wrapping_sub(begin).wrapping_mul(1_000_000) / rate) as u64
}

/// Accumulated slip in microseconds, zero for nonpositive counts.
pub fn count(ticks: i64) -> u64 {
    let rate = frequency(&STATE.count_frequency);
    if rate == 0 || ticks <= 0 {
        return 0;
    }
    (ticks.wrapping_mul(1_000_000) / rate) as u64
}
