//! The INPUT_TIMES row: delay=<steps> n=<inputs> then each interval's p10/p50/p90 in ms; reading it clears the
//! histograms.
use super::marks_log::share;
use super::state::STATE;
use super::types::{BINS, SPAN_NAMES, SPANS, Span};
use x4::Row;

/// The row's text for a plan delay of `delay` steps, then the histograms cleared. The row is written like one
/// snprintf chain, not through the builder's keys: the answer is its length, 0 when it does not fit.
pub fn status(row: &mut Row, delay: u32) -> i32 {
    row.append_text("delay=")
        .append_uint(delay)
        .append_text(" n=")
        .append_uint(STATE.counts.at(Span::ALL.0 as usize));
    let mut s = 0;
    while row.fits() && s < SPANS {
        let span = Span(s as u32);
        row.append_text(" ").append_text(SPAN_NAMES[s]).append_text("=");
        row.format_f64(c"%.2f", share(span, 10)).append_text("/");
        row.format_f64(c"%.2f", share(span, 50)).append_text("/");
        row.format_f64(c"%.2f", share(span, 90));
        s += 1;
    }
    STATE.bins.fill([0; BINS]);
    STATE.counts.fill(0);
    row.end()
}
