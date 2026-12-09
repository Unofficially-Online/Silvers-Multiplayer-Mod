//! The stages of an input's way and the intervals between them.

/// Ticks the ring of marks covers.
pub const RING: usize = 64;
/// Histogram bins per interval: 0.5 ms each.
pub const BINS: usize = 1600;
/// Bins per millisecond (the bin of an interval is its milliseconds times this, floored).
pub const BINS_PER_MS: i64 = 2;
/// Milliseconds per second, for the counter's frequency.
pub const MS_PER_SECOND: i64 = 1000;

x4::c_enum! {
    /// A moment on an input's way, in order; the index into a tick's marks.
    pub Stage: u32 {
        /// The keyboard was read.
        KEYS = 0,
        /// The mouse was read.
        MOUSE = 1,
        /// The input was captured into a record.
        CAPTURE = 2,
        /// The record was sent.
        SEND = 3,
        /// The step was permitted.
        PERMIT = 4,
    }
}
/// How many stages there are.
pub const STAGES: usize = 5;

x4::c_enum! {
    /// An interval of the way; the index into the histograms.
    pub Span: u32 {
        /// Capture to capture.
        PERIOD = 0,
        /// Keys read to capture.
        KEYS_CAPTURE = 1,
        /// Mouse read to capture.
        MOUSE_CAPTURE = 2,
        /// Capture to send.
        CAPTURE_SEND = 3,
        /// Send to permit.
        SEND_PERMIT = 4,
        /// Permit to the step start.
        PERMIT_START = 5,
        /// Step start to apply.
        START_APPLY = 6,
        /// Capture to apply.
        ALL = 7,
    }
}
/// How many intervals there are.
pub const SPANS: usize = 8;
/// The row's name of each interval, by `Span`.
pub const SPAN_NAMES: [&str; SPANS] = [
    "period",
    "keys_capture",
    "mouse_capture",
    "capture_send",
    "send_permit",
    "permit_start",
    "start_apply",
    "all",
];

/// The marks of one capture tick. Written field by field (the main and UI threads mark other stages of one tick
/// at the same time), so each field is its own cell.
#[repr(C)]
pub struct Marks {
    /// The tick these marks belong to.
    pub tick: x4::Cell<u64>,
    /// The counter value at each stage's first mark; 0 = not marked.
    pub at: x4::Cell<[i64; STAGES]>,
}

impl Marks {
    /// Nothing marked.
    pub const fn new() -> Self {
        Self { tick: x4::Cell::new(0), at: x4::Cell::new([0; STAGES]) }
    }
}

x4::cell_struct!(Marks { tick, at });
