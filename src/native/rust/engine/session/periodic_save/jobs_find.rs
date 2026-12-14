//! Finding jobs: a job's state as its thread published it, save T's job, the job a new save takes (C's
//! psave_job_state, psave_job_of and the boundary's choice).
use x4::Ordering;

use super::state::STATE;
use super::types::{DONE, HASHING, JOBS, Job};

/// A job's state, read with C's interlocked compare (0x7fffffff -> 0: never a state, so a read) (C's
/// psave_job_state).
pub fn state(job: &Job) -> i32 {
    match job.state.compare_exchange(0x7fff_ffff, 0, Ordering::SeqCst, Ordering::SeqCst) {
        Ok(was) | Err(was) => was,
    }
}

/// Save T's job: the newest of that tick (T 0: the newest done one); None when there is none (C's psave_job_of).
pub fn job_of(tick: u64) -> Option<usize> {
    let mut best: Option<usize> = None;
    for (i, job) in STATE.jobs.iter().enumerate() {
        let state = state(job);
        if state != 0
            && (if tick != 0 { job.tick.get() == tick } else { state == DONE })
            && best.is_none_or(|b| job.seq.get() > STATE.jobs[b].seq.get())
        {
            best = Some(i);
        }
    }
    best
}

/// The job a new save takes: the oldest one not hashing; the last one (hashed on the step) when all JOBS hash.
pub fn free() -> usize {
    let mut taken = JOBS;
    for (i, job) in STATE.jobs.iter().enumerate().take(JOBS) {
        if state(job) != HASHING && (taken == JOBS || job.seq.get() < STATE.jobs[taken].seq.get()) {
            taken = i;
        }
    }
    taken
}
