//! The INPUT_TIMES row: delay=<steps> n=<inputs> then each interval's p10/p50/p90 in ms; reading it clears the
//! histograms.
use super::c_api as state;
use super::marks_log::share;
use super::types::{BINS, SPANS, Span};
use x4::Row;

/// Write the delay and interval percentiles, clear the histograms and return zero on truncation.
pub fn status(row: &mut Row, delay: u32) -> i32 {
    row.append_text("delay=")
        .append_uint(delay)
        .append_text(" n=")
        .append_uint(state::counts().at(Span::ALL.0 as usize));
    let mut s = 0;
    while row.fits() && s < SPANS {
        let span = Span(s as u32);
        row.append_text(" ").append_ctext(state::span_name(span.0)).append_text("=");
        row.format_f64(c"%.2f", share(span, 10)).append_text("/");
        row.format_f64(c"%.2f", share(span, 50)).append_text("/");
        row.format_f64(c"%.2f", share(span, 90));
        s += 1;
    }
    state::bins().fill([0; BINS]);
    state::counts().fill(0);
    row.end()
}
