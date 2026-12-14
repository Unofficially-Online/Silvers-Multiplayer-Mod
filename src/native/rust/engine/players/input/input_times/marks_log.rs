//! Marks, intervals and the shares of a histogram.
use super::c_api as state;
use super::types::{BINS, BINS_PER_MS, MS_PER_SECOND, RING, Span, Stage};

/// The clock: the test's fixed reading, else the performance counter.
fn now() -> i64 {
    let fixed = state::now_override().get();
    if fixed != 0 {
        return fixed;
    }
    x4::os::performance_counter()
}

/// The ring place of a capture tick.
fn ring_place(tick: u64) -> usize {
    (tick % RING as u64) as usize
}

/// Keep the first timestamp for each stage, including when the frame or permit is repeated.
pub fn mark(stage: Stage, tick: u64) {
    let row = &state::rows()[ring_place(tick)];
    if row.tick.get() != tick {
        // C's memset first (tick 0, marks 0), then the new tick, in this order for the other thread.
        row.tick.set(0);
        row.at.fill(0);
        row.tick.set(tick);
    }
    let index = stage.0 as usize;
    if row.at.at(index) == 0 {
        row.at.set_at(index, now());
    }
}

/// The start of each admitted step.
pub fn start() {
    state::start_at().set(now());
}

/// One sample of interval `span` from counter value `from` to `to`; nothing when either is unmarked.
pub fn span(span: Span, from: i64, to: i64) {
    if from == 0 || to == 0 {
        return;
    }
    let clock = state::frequency();
    if clock.get() == 0 {
        let frequency = x4::os::performance_frequency();
        clock.set(if frequency != 0 { frequency } else { 1 });
    }
    let mut bin =
        if to > from { (to - from).wrapping_mul(BINS_PER_MS * MS_PER_SECOND) / clock.get() } else { 0 };
    if bin >= BINS as i64 {
        bin = BINS as i64 - 1;
    }
    let (row, at) = (span.0 as usize, bin as usize);
    let bins = state::bins();
    if bins.at2(row, at) < u16::MAX {
        bins.set_at2(row, at, bins.at2(row, at) + 1);
        state::counts().bump_at(span.0 as usize);
    }
}

/// The own record captured at tick `c` is replayed now: every interval of its way gets a sample.
pub fn apply(c: u64) {
    let rows = state::rows();
    let row = &rows[ring_place(c)];
    let before = &rows[ring_place(c.wrapping_sub(1))];
    if c == 0 || row.tick.get() != c || row.at.at(Stage::CAPTURE.0 as usize) == 0 {
        return;
    }
    let at = |stage: Stage| row.at.at(stage.0 as usize);
    let now = now();
    if before.tick.get() == c - 1 {
        span(Span::PERIOD, before.at.at(Stage::CAPTURE.0 as usize), at(Stage::CAPTURE));
    }
    span(Span::KEYS_CAPTURE, at(Stage::KEYS), at(Stage::CAPTURE));
    span(Span::MOUSE_CAPTURE, at(Stage::MOUSE), at(Stage::CAPTURE));
    span(Span::CAPTURE_SEND, at(Stage::CAPTURE), at(Stage::SEND));
    span(Span::SEND_PERMIT, at(Stage::SEND), at(Stage::PERMIT));
    span(Span::PERMIT_START, at(Stage::PERMIT), state::start_at().get());
    span(Span::START_APPLY, state::start_at().get(), now);
    span(Span::ALL, at(Stage::CAPTURE), now);
}

/// The middle of the bin that holds `percent` of the samples, in ms; -1 with no sample.
pub fn share(span: Span, percent: u32) -> f64 {
    let index = span.0 as usize;
    let counts = state::counts();
    let want = counts.at(index).wrapping_mul(percent).wrapping_add(99) / 100;
    let mut seen = 0u32;
    if counts.at(index) == 0 {
        return -1.0;
    }
    let bins = state::bins();
    for i in 0..BINS {
        seen = seen.wrapping_add(u32::from(bins.at2(index, i)));
        if seen >= if want != 0 { want } else { 1 } {
            return 0.5 * i as f64 + 0.25;
        }
    }
    0.5 * BINS as f64
}
