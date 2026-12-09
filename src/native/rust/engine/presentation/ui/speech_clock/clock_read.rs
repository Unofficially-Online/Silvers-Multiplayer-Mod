//! X4's unpaused clock as the status row and the tests read it.
use x4::data::timer_base;
use x4::image;

/// The clock's value, 0 when unreadable (C: sclock_read; a failed read may leave it partly written, as C's).
pub fn read() -> f64 {
    let mut value = [0.0f64];
    image::address(timer_base::global::UNPAUSED_REAL_TIME.rva).read_slice(&mut value);
    value[0]
}
