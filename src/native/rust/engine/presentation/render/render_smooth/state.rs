//! Sample lifetime and elapsed-time accounting.
use x4::c::CVar;
use x4::os;

use super::c_api as c;

/// Discard both generations and the last interval, preserving accumulated statistics.
pub fn reset() {
    c::valid.set(0);
    let cam = c::camera();
    cam.valid.set(0);
    cam.drawn_valid.set(0);
    c::set_count(1, 0);
    c::set_count(0, 0);
    c::have_last.set(0);
}

/// Add one to a C-owned unsigned counter.
pub fn bump(counter: &CVar<u64>) {
    counter.set(counter.get().wrapping_add(1));
}

/// Account for a completed sample or draw, excluding early refusals.
pub fn elapsed(start: i64, last: &CVar<u64>, sum: &CVar<u64>, peak: &CVar<u64>) {
    let us = c::us(os::performance_counter().wrapping_sub(start));
    last.set(us);
    sum.set(sum.get().wrapping_add(us));
    if us > peak.get() {
        peak.set(us);
    }
}
