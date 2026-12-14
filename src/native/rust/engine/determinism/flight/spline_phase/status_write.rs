//! The SPLINE_CALC status row: the hook, the passengers' window and counts, the phase, the transform watch, the
//! test delay, the steering jobs, the jobs' sums and maxima, the route queue watch (C: scw_status).
use x4::{AtomicI64, Ordering, Row};

use super::c_api;
use super::state::STATE;

/// An interlocked counter's value as the row prints it.
fn get(count: &AtomicI64) -> i64 {
    count.load(Ordering::SeqCst)
}

/// The row into `row` (begun and ended by the caller).
pub fn write_status(row: &mut Row<'_>) {
    let (w, p, d) = (&STATE.watch, &STATE.phase, &STATE.drain);
    row.int("installed", STATE.installed.raw());
    row.int("restored", STATE.restored.raw());
    row.ctext("stage", w.stage.get());
    row.key("window");
    row.append_u64(w.from.get()).append_text(":").append_u64(w.to.get());
    row.i64("calls", get(&w.calls));
    row.i64("in_frame", get(&w.in_frame_calls));
    row.i64("rows", get(&w.rows));
    row.i64("dropped", get(&w.dropped));
    row.i64("failures", get(&w.failures));
    row.key("phase");
    row.append_int(c_api::phase_on()).append_text(":").append_i64(get(&p.drains)).append_text(":");
    row.append_i64(get(&p.jobs)).append_text(":").append_i64(get(&p.held)).append_text(":");
    row.append_i64(get(&p.timeouts)).append_text(":").append_i64(get(&p.max_us));
    row.key("xform");
    row.append_int(w.xform_on.raw()).append_text(":").append_i64(get(&w.xform_rows));
    row.key("delay");
    row.append_int(STATE.delay_ms.load(Ordering::SeqCst)).append_text(":").append_i64(get(&STATE.delayed));
    row.key("steer");
    row.append_i64(get(&p.steer_calls)).append_text(":").append_i64(get(&p.steer_held));
    row.key("us");
    row.append_i64(get(&d.route_us_sum)).append_text(":").append_i64(get(&d.steer_us_sum));
    row.key("max");
    row.append_i64(get(&d.route_us_max)).append_text(":").append_i64(get(&d.steer_us_max));
    row.key("rqw");
    row.append_u64(w.rqw_from.get()).append_text(":").append_u64(w.rqw_to.get()).append_text(":");
    row.append_i64(get(&w.rqw_rows));
}
