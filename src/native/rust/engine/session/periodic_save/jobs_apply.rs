//! A save's job: the free job takes the save X4 made and hashes it on its own thread at below normal priority, or
//! on the step when all JOBS still hash or no thread starts (the boundary's end; C's psave_job_main). The file
//! work itself is the kept C job run (periodic_save/c_kept_job.h).
use x4::thread::WAIT_FOREVER;
use x4::{Address, Ordering};

use super::c_api;
use super::jobs_find;
use super::state::STATE;
use super::types::{
    BELOW_NORMAL, HASHING, IDLE, JOBS, Job, NAME_BYTES, PATH_UNITS, SAVED, SHA_BYTES, WHY_BYTES,
};

/// Start save T's job after X4 saved: `flag_found` when the raw save had X4's compress byte, `was` its value
/// before the save (C's psave_boundary from 'psave.state = PSAVE_SAVED' on).
pub fn start(flag_found: bool, was: u8) {
    let index = jobs_find::free();
    let job = &STATE.jobs[index];
    let arming = &STATE.arming;
    arming.state.set(SAVED);
    if let Some(old) = job.thread.get() {
        // its thread is past its last write
        let _ = old.close();
        job.thread.set(None);
    }
    clear(job);
    job.first_gz.set(i32::from(!flag_found || was == 0));
    STATE.job_seq.bump();
    job.seq.set(STATE.job_seq.get());
    job.tick.set(arming.tick.get());
    job.drop.set(arming.drop.get());
    job.save_us.set(arming.save_us.get());
    // X4 wrote the XML because of this save's switch (a profile without compression: as raw)
    job.gzip.set(i32::from(arming.gzip.get() != 0 && flag_found && was != 0));
    job.folder.set(arming.folder.get());
    job.name.set(arming.name.get());
    job.state.swap(HASHING, Ordering::SeqCst);
    if index != JOBS {
        job.thread.set(crate::diagnostics::mem_count::start(0, run, Address::new(index), 0));
        if let Some(started) = job.thread.get() {
            let _ = started.set_priority(BELOW_NORMAL);
            return;
        }
    }
    STATE.jobs_inline.bump();
    c_api::job_run(index);
}

/// C's memset of a job: every field 0 (plain stores; the job's thread, if any, is past its last write).
fn clear(job: &Job) {
    job.state.store(IDLE, Ordering::Relaxed);
    job.first_gz.set(0);
    job.written_raw.set(0);
    job.gzip.set(0);
    job.seq.set(0);
    job.pad.set(0);
    job.tick.set(0);
    job.drop.set(0);
    job.bytes.set(0);
    job.save_us.set(0);
    job.gzip_us.set(0);
    job.folder.set([0; PATH_UNITS]);
    job.name.set([0; NAME_BYTES]);
    job.why.set([0; WHY_BYTES]);
    job.sha.set([0; SHA_BYTES]);
    job.thread.set(None);
}

/// A job's thread: after the tests' hold event, the job run of job `index` (the thread's argument; C passes the
/// job's address) (C's psave_job_main).
pub extern "system" fn run(index: Address) -> u32 {
    if let Some(hold) = STATE.hold_test.get() {
        let _ = hold.wait(WAIT_FOREVER);
    }
    c_api::job_run(index.value());
    0
}
