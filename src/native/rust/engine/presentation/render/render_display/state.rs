//! Updates to counters, arrays and records that stay in the C translation unit.
use x4::c::CVar;

/// Increment a diagnostic counter with unsigned C arithmetic.
pub fn bump(value: &CVar<u64>) {
    value.set(value.get().wrapping_add(1));
}

/// Retain the largest observed sample size.
pub fn peak(max: &CVar<u64>, count: u32) {
    if u64::from(count) > max.get() {
        max.set(u64::from(count));
    }
}

/// Strict comparison preserves the old value on NaN and ties.
pub fn largest(value: &CVar<f64>, sample: f64) {
    if sample > value.get() {
        value.set(sample);
    }
}

/// Accumulate one frame's elapsed time, retaining both total and maximum.
pub fn account(total: &CVar<u64>, maximum: &CVar<u64>, elapsed: u64) {
    total.set(total.get().wrapping_add(elapsed));
    if elapsed > maximum.get() {
        maximum.set(elapsed);
    }
}
