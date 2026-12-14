//! Only the two function-local frequency caches live here. All shared counters stay in C.
use x4::Cell;

/// QueryPerformanceFrequency returns a fixed rate, cached separately by each converter.
#[repr(C, align(16))]
pub struct State {
    /// The interval helper's frequency, filled on the first successful call from any timing path.
    pub interval_frequency: Cell<i64>,
    /// The count helper's frequency, filled when the UI first reads the pace slip.
    pub count_frequency: Cell<i64>,
}

/// The two caches start at zero, as C's static LARGE_INTEGER values do.
pub static STATE: State = State { interval_frequency: Cell::new(0), count_frequency: Cell::new(0) };
