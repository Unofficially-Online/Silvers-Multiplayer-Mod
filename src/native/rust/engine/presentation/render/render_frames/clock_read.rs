//! The performance counter, its frequency and microseconds (C's rf_qpc, rf_freq, rf_us; many render and UI
//! modules call them).
use x4::os;

use super::state::STATE;

/// QueryPerformanceCounter.
pub fn qpc() -> i64 {
    os::performance_counter()
}

/// QueryPerformanceFrequency, asked until it answered (C's function-static LARGE_INTEGER).
pub fn freq() -> i64 {
    if STATE.frequency.get() == 0 {
        STATE.frequency.set(os::performance_frequency());
    }
    STATE.frequency.get()
}

/// Counter ticks as microseconds; 0 for no time or no frequency.
pub fn us(ticks: i64) -> u64 {
    let f = freq();
    if ticks > 0 && f != 0 { (ticks.wrapping_mul(1_000_000) / f) as u64 } else { 0 }
}

/// Microseconds as counter ticks (C's `(int64_t)X * rf_freq() / 1000000`).
pub fn ticks_of_us(us: i64) -> i64 {
    us.wrapping_mul(freq()) / 1_000_000
}
