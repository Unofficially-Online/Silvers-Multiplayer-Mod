//! The UI and main threads mark individual fields in the same C rows.
//! Tests set the clock and inspect the histograms through the original C names.
use x4::c::{c_char, c_int, refer};
use x4::{CText, Cell};

use super::types::Marks;
use super::{lua_export as methods, marks_log as marks, status_write as status, types};

/// The fresh cursor's status part (players/input/pilot_fresh.h) written into `room`, the bytes of the row left.
pub fn fresh_status(room: &mut [u8]) -> c_int {
    pfresh_status(room.as_mut_ptr().cast::<c_char>(), room.len())
}

/// First timestamp of each stage for each capture tick.
pub fn rows() -> &'static [Marks; types::RING] {
    refer(rows_c().cast()).expect("itime_rows")
}

/// Half-millisecond histogram bins for each interval.
pub fn bins() -> &'static Cell<[[u16; types::BINS]; types::SPANS]> {
    refer(bins_c().cast()).expect("itime_bins")
}

/// Number of samples accepted into each histogram.
pub fn counts() -> &'static Cell<[u32; types::SPANS]> {
    refer(counts_c().cast()).expect("itime_counts")
}

/// Counter reading at the start of the admitted step.
pub fn start_at() -> &'static Cell<i64> {
    refer(start_at_c().cast()).expect("itime_start_at")
}

/// Counter ticks per second, initialized on the first sample.
pub fn frequency() -> &'static Cell<i64> {
    refer(frequency_c().cast()).expect("itime_frequency")
}

/// Fixed counter reading supplied by tests, or zero for the live clock.
pub fn now_override() -> &'static Cell<i64> {
    refer(now_override_c().cast()).expect("itime_now_override")
}

x4::c_api! {
    module "players/input/input_times" prefix x4itime;
    functions {
        fn itime_mark(stage: u32, tick: u64) = marks::mark(types::Stage(stage), tick);
        fn itime_start() = marks::start();
        fn itime_span(span: u32, from: i64, to: i64) = marks::span(types::Span(span), from, to);
        fn itime_apply(c: u64) = marks::apply(c);
        fn itime_share(span: u32, percent: u32) -> f64 = marks::share(types::Span(span), percent);
        fn itime_status(out: *mut c_char, capacity: usize, delay: u32) -> c_int = {
            assert!(capacity == 0 || !out.is_null(), "itime_status buffer");
            x4::c::row(out, capacity, |row| {
                status::status(row, delay);
            })
        };
    }
    lua {
        lua_input_times_status = methods::input_times_status;
    }
    imports {
        fn rows_c() -> *mut Marks = "itime_rows";
        fn bins_c() -> *mut u16 = "itime_bins[0]";
        fn counts_c() -> *mut u32 = "itime_counts";
        fn start_at_c() -> *mut i64 = "&itime_start_at";
        fn frequency_c() -> *mut i64 = "&itime_frequency";
        fn now_override_c() -> *mut i64 = "&itime_now_override";
        fn span_name(index: u32) -> CText = "itime_names[index]";
        fn pilot_delay() -> u32 = "pilot_delay";
        fn pfresh_status(out: *mut c_char, capacity: usize) -> c_int = "pfresh_status(out, capacity)";
    }
    constants {
        ITIME_RING = types::RING;
        ITIME_BINS = types::BINS;
        ITIME_KEYS = types::Stage::KEYS.0;
        ITIME_MOUSE = types::Stage::MOUSE.0;
        ITIME_CAPTURE = types::Stage::CAPTURE.0;
        ITIME_SEND = types::Stage::SEND.0;
        ITIME_PERMIT = types::Stage::PERMIT.0;
        ITIME_STAGES = types::STAGES;
        ITIME_PERIOD = types::Span::PERIOD.0;
        ITIME_KEYS_CAPTURE = types::Span::KEYS_CAPTURE.0;
        ITIME_MOUSE_CAPTURE = types::Span::MOUSE_CAPTURE.0;
        ITIME_CAPTURE_SEND = types::Span::CAPTURE_SEND.0;
        ITIME_SEND_PERMIT = types::Span::SEND_PERMIT.0;
        ITIME_PERMIT_START = types::Span::PERMIT_START.0;
        ITIME_START_APPLY = types::Span::START_APPLY.0;
        ITIME_ALL = types::Span::ALL.0;
        ITIME_SPANS = types::SPANS;
    }
    layouts {
        type itime_row = Marks { tick: tick, at: at };
    }
}
