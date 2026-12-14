//! Track the native batch jobs through their command splices, including exceptional exits.
use x4::c::Opaque;
use x4::data::pathing_batch_job;
use x4::{guard, os, thread};

use super::c_api;

/// X4's batch job and the C test's replacement.
type Job = extern "C" fn(Opaque, Opaque);

/// Count entry before the job and completion in its finally handler.
pub fn run(job: Option<Job>, slot: Opaque, scratch: Opaque) {
    c_api::job_started();
    guard::finally(
        || job.expect("batch job")(slot, scratch),
        || {
            c_api::job_done();
        },
    );
}

/// Enter the native batch job through the completion wrapper.
pub fn dispatch(slot: Opaque, scratch: Opaque) {
    run(Some(pathing_batch_job::proposed::function::RUN.as_c_fn::<Job>()), slot, scratch);
}

/// Convert a performance counter interval using the frequency queried at this measurement.
pub fn elapsed_us(from: i64, to: i64) -> u64 {
    let frequency = os::performance_frequency();
    if frequency == 0 || to < from {
        return 0;
    }
    (to.wrapping_sub(from).wrapping_mul(1_000_000) / frequency) as u64
}

/// Wait through the timeout millisecond, sampling the completed count before the started count.
pub fn drain(timeout_ms: u32) -> Option<u64> {
    let start = os::performance_counter();
    let begin = os::tick_count64();
    while c_api::done() != c_api::started() {
        if os::tick_count64().wrapping_sub(begin) > u64::from(timeout_ms) {
            c_api::set_stage(c"drain_timeout");
            return None;
        }
        thread::switch_to_thread();
    }
    Some(elapsed_us(start, os::performance_counter()))
}
