//! Read the performance counter before the frequency, retaining the worker's signed arithmetic.
use x4::os;

/// Microseconds between two samples. Ignore reversed samples and a missing frequency.
pub fn micros(from: i64, to: i64, frequency: i64) -> u64 {
    if frequency == 0 || to < from {
        return 0;
    }
    to.wrapping_sub(from).wrapping_mul(1000000).wrapping_div(frequency) as u64
}

/// Elapsed microseconds since a counter value.
pub fn since(from: i64) -> u64 {
    micros(from, os::performance_counter(), os::performance_frequency())
}
