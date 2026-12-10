//! The figures' arithmetic: a count's growth and the milliseconds between two counter readings.
use x4::os;

/// A + figure: the growth since the base, 0 when it went down (swatch_plus).
pub fn plus(now: u64, base: u64) -> u64 {
    now.saturating_sub(base)
}

/// Milliseconds between two performance counter readings, 0 when not after (swatch_ms).
pub fn ms(from: i64, to: i64) -> u64 {
    let frequency = os::performance_frequency();
    if frequency > 0 && to > from {
        // C: (uint64_t)((to - from) * 1000 / f.QuadPart), in int64_t
        (to.wrapping_sub(from).wrapping_mul(1000) / frequency) as u64
    } else {
        0
    }
}
