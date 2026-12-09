//! What the C unit sees of input times while C code still reads it (tools/dev/rust_shell.py).
use x4::c::{c_char, c_int};

use super::types::Marks;
use super::{lua_export as methods, marks_log as marks, state::STATE, status_write as status, types};

/// The fresh cursor's status part (players/input/pilot_fresh.h) written into `room`, the bytes of the row left.
pub fn fresh_status(room: &mut [u8]) -> c_int {
    pfresh_status(room.as_mut_ptr().cast::<c_char>(), room.len())
}

x4::c_api! {
    module "players/input/input_times" prefix x4itime;
    state {
        itime_counts: [u32; 8] = STATE.counts;
        itime_start_at: i64 = STATE.start_at;
        itime_frequency: i64 = STATE.frequency;
        itime_now_override: i64 = STATE.now_override;
        itime_rows: [Marks; 64] = STATE.rows;
        itime_bins: [[u16; 1600]; 8] = STATE.bins;
    }
    functions {
        fn itime_mark(stage: u32, tick: u64) = marks::mark(types::Stage(stage), tick);
        fn itime_start() = marks::start();
        fn itime_span(span: u32, from: i64, to: i64) = marks::span(types::Span(span), from, to);
        fn itime_apply(c: u64) = marks::apply(c);
        fn itime_share(span: u32, percent: u32) -> f64 = marks::share(types::Span(span), percent);
        fn itime_status(out: *mut c_char, capacity: usize, delay: u32) -> c_int =
            x4::c::row(out, capacity, |row| {
                status::status(row, delay);
            });
    }
    lua {
        lua_input_times_status = methods::input_times_status;
    }
    imports {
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
